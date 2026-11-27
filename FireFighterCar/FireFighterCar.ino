/*
  Fire-fighting robot car
  Board: Arduino UNO R4 Minima
  Wiring: Robot_Car_Wiring.xlsx (UNO R4 Pin Map tab)

  What it does
  - Reads 3 IR flame sensors: left (A1), center (A0), right (A2).
  - Patrol: drives forward for 5 s, then stops and watches for a flame
    for 15 s. No flame by then? It drives for another 5 s, and so on.
    (Change PATROL_DRIVE_MS and PATROL_WAIT_MS to adjust.)
  - It looks for flames the whole time, while driving and while waiting.
  - Flame on one side: turns on the spot toward it until the center
    sensor sees it.
  - Flame straight ahead: drives straight toward it for APPROACH_MS,
    then stops, aims the pipe with the servo, THEN starts the pump,
    sweeps the pipe across the flame, and stops once it's out.
  - Every movement drives all four wheels together, using the same motor
    logic as HardwareTest: forward = all four forward, turning = left pair
    one way and right pair the other. Each move is set once and held.
  - After spraying, it waits 15 s watching for the flame to come back,
    then carries on patrolling.

  The car has no obstacle sensor, so it will drive into walls. Set
  PATROL_TURN_MS above 0 to make it turn after each drive, so it heads
  a new way each time.

  Setting APPROACH_MS: the flame sensors only say "flame / no flame",
  not how far away it is. So the car drives toward the flame for a set
  time. Put a candle where the sensors first see it, and change
  APPROACH_MS until the car stops about 20-30 cm from the flame.

  Power rule: the servo and the pump are never started at the same moment.
  Starting both together would need more current than the Arduino's 5V
  regulator can give, and the board would reset.
*/

#include <Servo.h>

// ----------------------------------------------------------------------
// Pins (these match the wiring sheet - don't change unless you rewire)
// ----------------------------------------------------------------------
const uint8_t PIN_ENA = 5;        // left motors speed (PWM)
const uint8_t PIN_IN1 = 2;        // left motors direction
const uint8_t PIN_IN2 = 4;
const uint8_t PIN_ENB = 6;        // right motors speed (PWM)
const uint8_t PIN_IN3 = 7;        // right motors direction
const uint8_t PIN_IN4 = 8;
const uint8_t PIN_SERVO = 9;      // pipe-aiming servo signal
const uint8_t PIN_RELAY = 3;      // pump relay IN
const uint8_t PIN_IR_CENTER = A0;
const uint8_t PIN_IR_LEFT   = A1;
const uint8_t PIN_IR_RIGHT  = A2;

// ----------------------------------------------------------------------
// Settings you may need to change
// ----------------------------------------------------------------------
const int  SENSOR_ACTIVE  = LOW;   // most flame sensors pull OUT low when they see a flame
const int  RELAY_ON       = LOW;   // most blue relay modules are active-LOW
const bool LEFT_REVERSED  = false; // true if the left wheels run backward when told "forward"
const bool RIGHT_REVERSED = false; // true if the right wheels run backward when told "forward"

// Patrol (when no flame is seen)
const unsigned long PATROL_DRIVE_MS = 5000;   // drive forward this long...
const unsigned long PATROL_WAIT_MS  = 15000;  // ...then stop and watch this long, then drive again
const unsigned long PATROL_TURN_MS  = 0;      // turn right this long after each drive (0 = don't turn)

// Pipe angles (depend on how the servo is mounted - check with HardwareTest)
const int SERVO_CENTER     = 90;
const int SERVO_LEFT       = 135;
const int SERVO_RIGHT      = 45;
const int SWEEP_HALF_WIDTH = 20;   // degrees either side of the aim point while spraying

// Motor speeds, 0-255. 255 = full power (the most the L298N can give).
// Lower them if the car is too fast to control.
const int PATROL_SPEED  = 255;    // driving while patrolling
const int FORWARD_SPEED = 255;    // driving toward a flame
const int TURN_SPEED    = 255;    // turning on the spot needs the most push with 4 wheels

// Timings in milliseconds
const unsigned long STARTUP_DELAY_MS = 3000;  // time to put the car down after switching on
const unsigned long APPROACH_MS      = 1000;  // how long to drive toward a flame before spraying
const unsigned long FORWARD_STEP_MS  = 100;   // re-check the sensors this often while driving
const unsigned long LOST_RESET_MS    = 1000;  // flame gone this long = go back to patrolling
const unsigned long TURN_STEP_MS     = 50;    // re-check the sensors this often while turning
const unsigned long ALIGN_TIMEOUT_MS = 2500;  // can't line up by then? spray sideways instead
const unsigned long SERVO_SETTLE_MS  = 500;   // servo must arrive BEFORE the pump starts
const unsigned long MAX_SPRAY_MS     = 8000;  // never run the pump longer than this in one go
const unsigned long EXTRA_SPRAY_MS   = 1500;  // keep spraying this long after the flame disappears
const unsigned long COOLDOWN_MS      = 1000;  // pause after spraying before looking again
const int           SWEEP_STEP_DEG   = 2;
const unsigned long SWEEP_STEP_MS    = 20;

const bool DEBUG = true;  // print what the car is doing to the Serial Monitor at 115200 baud

// ----------------------------------------------------------------------

Servo pipe;

struct Flame {
  bool left;
  bool center;
  bool right;
};

// Declared up here, before any functions: the Arduino IDE adds its own
// function declarations above the first function, and they need this type.
enum PatrolPhase { PATROL_DRIVE, PATROL_TURN, PATROL_WAIT };

// ---------- Sensors ----------

// Reads one sensor 5 times; 3 or more hits counts as a flame (filters flicker).
bool sees(uint8_t pin) {
  uint8_t hits = 0;
  for (uint8_t i = 0; i < 5; i++) {
    if (digitalRead(pin) == SENSOR_ACTIVE) hits++;
    delay(2);
  }
  return hits >= 3;
}

Flame readFlame() {
  Flame f;
  f.left   = sees(PIN_IR_LEFT);
  f.center = sees(PIN_IR_CENTER);
  f.right  = sees(PIN_IR_RIGHT);
  return f;
}

bool anyFlame(const Flame &f) {
  return f.left || f.center || f.right;
}

void printFlame(const Flame &f) {
  static int last = -1;
  int now = (f.left << 2) | (f.center << 1) | f.right;
  if (now == last) return;  // only print when something changes
  last = now;
  Serial.print("Flame  L:");
  Serial.print(f.left);
  Serial.print("  C:");
  Serial.print(f.center);
  Serial.print("  R:");
  Serial.println(f.right);
}

// ---------- Motors (same logic as HardwareTest) ----------

int currentLeft  = 999;  // last speeds sent to the L298N (999 = nothing sent yet)
int currentRight = 999;

// One side (front + rear wheel together). speed: -255 (full reverse) to 255 (full forward).
void driveSide(uint8_t pinEn, uint8_t pinA, uint8_t pinB, int speed, bool reversed) {
  if (reversed) speed = -speed;
  speed = constrain(speed, -255, 255);
  digitalWrite(pinA, speed > 0 ? HIGH : LOW);
  digitalWrite(pinB, speed < 0 ? HIGH : LOW);
  analogWrite(pinEn, abs(speed));
}

// Both sides = all four wheels. Like HardwareTest, the pins are set once
// for each new movement and then held; repeating the same command does nothing.
void setMotors(int left, int right) {
  if (left == currentLeft && right == currentRight) return;
  currentLeft  = left;
  currentRight = right;
  driveSide(PIN_ENA, PIN_IN1, PIN_IN2, left, LEFT_REVERSED);
  driveSide(PIN_ENB, PIN_IN3, PIN_IN4, right, RIGHT_REVERSED);
}

void forward(int speed)   { setMotors(speed, speed); }    // all four forward
void turnLeft(int speed)  { setMotors(-speed, speed); }   // left pair back, right pair forward
void turnRight(int speed) { setMotors(speed, -speed); }   // left pair forward, right pair back
void stopMotors()         { setMotors(0, 0); }

// ---------- Pump ----------

void pump(bool on) {
  int offLevel = (RELAY_ON == LOW) ? HIGH : LOW;
  digitalWrite(PIN_RELAY, on ? RELAY_ON : offLevel);
}

// ---------- Patrol ----------

PatrolPhase phase = PATROL_DRIVE;
unsigned long phaseStart = 0;

void startPhase(PatrolPhase p) {
  phase = p;
  phaseStart = millis();
  if (!DEBUG) return;
  if (p == PATROL_DRIVE) Serial.println("Patrol: driving");
  if (p == PATROL_TURN)  Serial.println("Patrol: turning");
  if (p == PATROL_WAIT)  Serial.println("Patrol: waiting and watching");
}

// One small slice of the patrol; called over and over while no flame is seen.
void patrol() {
  unsigned long t = millis() - phaseStart;
  switch (phase) {
    case PATROL_DRIVE:
      if (t >= PATROL_DRIVE_MS) {
        stopMotors();
        startPhase(PATROL_TURN_MS > 0 ? PATROL_TURN : PATROL_WAIT);
      } else {
        forward(PATROL_SPEED);
      }
      break;
    case PATROL_TURN:
      if (t >= PATROL_TURN_MS) {
        stopMotors();
        startPhase(PATROL_WAIT);
      } else {
        turnRight(TURN_SPEED);
      }
      break;
    case PATROL_WAIT:
      stopMotors();
      if (t >= PATROL_WAIT_MS) startPhase(PATROL_DRIVE);
      break;
  }
  delay(20);
}

// ---------- Spraying ----------

void extinguish(int aimAngle) {
  stopMotors();
  if (DEBUG) {
    Serial.print("Spraying, aim ");
    Serial.println(aimAngle);
  }

  // 1. Aim the pipe first...
  pipe.write(aimAngle);
  delay(SERVO_SETTLE_MS);

  // 2. ...then start the pump (never both at the same moment).
  pump(true);

  int lo = constrain(aimAngle - SWEEP_HALF_WIDTH, 0, 180);
  int hi = constrain(aimAngle + SWEEP_HALF_WIDTH, 0, 180);
  int angle = aimAngle;
  int dir = 1;
  unsigned long start = millis();
  unsigned long lastSeen = millis();
  unsigned long lastCheck = 0;

  // 3. Sweep across the flame until it's gone (plus a little extra), or time runs out.
  while (millis() - start < MAX_SPRAY_MS) {
    angle += dir * SWEEP_STEP_DEG;
    if (angle >= hi) { angle = hi; dir = -1; }
    if (angle <= lo) { angle = lo; dir = 1; }
    pipe.write(angle);
    delay(SWEEP_STEP_MS);

    if (millis() - lastCheck >= 100) {  // look 10 times a second
      lastCheck = millis();
      if (anyFlame(readFlame())) {
        lastSeen = millis();
      } else if (millis() - lastSeen >= EXTRA_SPRAY_MS) {
        break;
      }
    }
  }

  // 4. Pump off first, then bring the pipe back to the middle.
  pump(false);
  delay(300);
  pipe.write(SERVO_CENTER);
  delay(SERVO_SETTLE_MS);
  if (DEBUG) Serial.println("Done spraying");
  delay(COOLDOWN_MS);
}

// ----------------------------------------------------------------------

void setup() {
  // Pump OFF before anything else, so it can't squirt at power-on.
  pinMode(PIN_RELAY, OUTPUT);
  pump(false);

  pinMode(PIN_ENA, OUTPUT);
  pinMode(PIN_IN1, OUTPUT);
  pinMode(PIN_IN2, OUTPUT);
  pinMode(PIN_ENB, OUTPUT);
  pinMode(PIN_IN3, OUTPUT);
  pinMode(PIN_IN4, OUTPUT);
  stopMotors();  // also sets up motor PWM before the servo claims a timer

  pinMode(PIN_IR_LEFT, INPUT);
  pinMode(PIN_IR_CENTER, INPUT);
  pinMode(PIN_IR_RIGHT, INPUT);

  pipe.attach(PIN_SERVO);
  pipe.write(SERVO_CENTER);

  // Don't wait for the Serial Monitor: the car must also run on battery alone.
  if (DEBUG) Serial.begin(115200);

  delay(STARTUP_DELAY_MS);
  if (DEBUG) Serial.println("Fire-fighting car ready");
  startPhase(PATROL_DRIVE);  // start by driving
}

bool huntingFlame = false;        // true while going after a flame
unsigned long alignStart    = 0;  // when we started turning toward a side flame (0 = not turning)
unsigned long approachTime  = 0;  // how long we've driven toward the current flame
unsigned long lostSince     = 0;  // when the flame disappeared (0 = still visible)
unsigned long lastForwardAt = 0;  // when the last forward step started (0 = not driving forward)

// After spraying: forget this flame and watch for 15 s before patrolling again.
void finishedSpraying() {
  huntingFlame = false;
  approachTime = 0;
  lastForwardAt = 0;
  alignStart = 0;
  startPhase(PATROL_WAIT);
}

void loop() {
  Flame f = readFlame();
  if (DEBUG) printFlame(f);

  // ---- No flame ----
  if (!anyFlame(f)) {
    alignStart = 0;
    lastForwardAt = 0;

    if (huntingFlame) {
      // We were going after a flame and lost it: stop and give it a moment to reappear.
      stopMotors();
      if (lostSince == 0) lostSince = millis();
      if (millis() - lostSince > LOST_RESET_MS) {
        huntingFlame = false;
        approachTime = 0;
        startPhase(PATROL_WAIT);  // watch before patrolling again
      }
      delay(50);
      return;
    }

    patrol();  // drive 5 s, watch 15 s, repeat
    return;
  }

  // ---- A flame is visible: stop patrolling and go after it ----
  if (!huntingFlame) {
    huntingFlame = true;
    if (DEBUG) Serial.println("Flame seen: going for it");
  }
  lostSince = 0;

  // Flame straight ahead (or seen by both sides): drive toward it, then spray.
  if (f.center || (f.left && f.right)) {
    alignStart = 0;

    // Count real driving time (including the time spent reading sensors).
    unsigned long nowMs = millis();
    if (lastForwardAt != 0) approachTime += nowMs - lastForwardAt;
    lastForwardAt = nowMs;

    if (approachTime >= APPROACH_MS) {
      stopMotors();
      extinguish(SERVO_CENTER);
      finishedSpraying();
      return;
    }

    // All four wheels straight ahead.
    forward(FORWARD_SPEED);
    delay(FORWARD_STEP_MS);  // keep driving; the next loop re-checks the sensors
    return;
  }

  // Flame on one side only: turn on the spot toward it (all four wheels).
  lastForwardAt = 0;
  if (alignStart == 0) alignStart = millis();

  if (millis() - alignStart > ALIGN_TIMEOUT_MS) {
    // Couldn't line up (e.g. stuck against something): aim the pipe sideways instead.
    extinguish(f.left ? SERVO_LEFT : SERVO_RIGHT);
    finishedSpraying();
    return;
  }

  // Keep turning smoothly; the next loop re-checks the sensors and switches
  // to driving forward as soon as the center sensor sees the flame.
  if (f.left) turnLeft(TURN_SPEED);
  else        turnRight(TURN_SPEED);
  delay(TURN_STEP_MS);
}
