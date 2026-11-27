/*
  Hardware test for the fire-fighting robot car
  Board: Arduino UNO R4 Minima

  Run this ONCE before the main sketch, with the wheels off the ground.
  1. Upload with the battery switch OFF.
  2. Open the Serial Monitor at 115200 baud (keep the USB cable in).
  3. Switch the battery ON and press the Arduino's RESET button.

  It tests each part one at a time and tells you what should happen.
  After the tests, it keeps printing the 3 flame sensors so you can
  check them with a candle.
*/

#include <Servo.h>

// Same pins and settings as FireFighterCar.ino
const uint8_t PIN_ENA = 5;
const uint8_t PIN_IN1 = 2;
const uint8_t PIN_IN2 = 4;
const uint8_t PIN_ENB = 6;
const uint8_t PIN_IN3 = 7;
const uint8_t PIN_IN4 = 8;
const uint8_t PIN_SERVO = 9;
const uint8_t PIN_RELAY = 3;
const uint8_t PIN_IR_CENTER = A0;
const uint8_t PIN_IR_LEFT   = A1;
const uint8_t PIN_IR_RIGHT  = A2;

const int  SENSOR_ACTIVE  = LOW;
const int  RELAY_ON       = LOW;
const bool LEFT_REVERSED  = false;
const bool RIGHT_REVERSED = false;

const int SERVO_CENTER = 90;
const int SERVO_LEFT   = 135;
const int SERVO_RIGHT  = 45;

const int TEST_SPEED = 255;  // full power

Servo pipe;

void driveSide(uint8_t pinEn, uint8_t pinA, uint8_t pinB, int speed, bool reversed) {
  if (reversed) speed = -speed;
  speed = constrain(speed, -255, 255);
  digitalWrite(pinA, speed > 0 ? HIGH : LOW);
  digitalWrite(pinB, speed < 0 ? HIGH : LOW);
  analogWrite(pinEn, abs(speed));
}

void setMotors(int left, int right) {
  driveSide(PIN_ENA, PIN_IN1, PIN_IN2, left, LEFT_REVERSED);
  driveSide(PIN_ENB, PIN_IN3, PIN_IN4, right, RIGHT_REVERSED);
}

void pump(bool on) {
  int offLevel = (RELAY_ON == LOW) ? HIGH : LOW;
  digitalWrite(PIN_RELAY, on ? RELAY_ON : offLevel);
}

void step(const char *message) {
  Serial.println();
  Serial.println(message);
  delay(1500);  // time to read the message and watch
}

void setup() {
  pinMode(PIN_RELAY, OUTPUT);
  pump(false);
  pinMode(PIN_ENA, OUTPUT);
  pinMode(PIN_IN1, OUTPUT);
  pinMode(PIN_IN2, OUTPUT);
  pinMode(PIN_ENB, OUTPUT);
  pinMode(PIN_IN3, OUTPUT);
  pinMode(PIN_IN4, OUTPUT);
  setMotors(0, 0);
  pinMode(PIN_IR_LEFT, INPUT);
  pinMode(PIN_IR_CENTER, INPUT);
  pinMode(PIN_IR_RIGHT, INPUT);
  pipe.attach(PIN_SERVO);
  pipe.write(SERVO_CENTER);

  Serial.begin(115200);
  delay(3000);
  Serial.println("=== Hardware test ===");

  step("1. BOTH LEFT wheels (front + rear) should spin FORWARD for 2 seconds.");
  setMotors(TEST_SPEED, 0); delay(2000); setMotors(0, 0);
  Serial.println("   Only one turned? That motor's wires in OUT1/OUT2 or its solder joints.");
  Serial.println("   Neither turned? Check ENA (enable pin, cap removed), IN1, IN2 and the GND wire.");
  Serial.println("   Wrong way? Set LEFT_REVERSED = true (or swap the wires in OUT1 and OUT2).");

  step("2. BOTH RIGHT wheels (front + rear) should spin FORWARD for 2 seconds.");
  setMotors(0, TEST_SPEED); delay(2000); setMotors(0, 0);
  Serial.println("   Only one turned? That motor's wires in OUT3/OUT4 or its solder joints.");
  Serial.println("   Neither turned? Check ENB (enable pin, cap removed), IN3, IN4 and the GND wire.");
  Serial.println("   Wrong way? Set RIGHT_REVERSED = true (or swap the wires in OUT3 and OUT4).");

  step("3. ALL FOUR wheels should spin FORWARD together for 2 seconds.");
  setMotors(TEST_SPEED, TEST_SPEED); delay(2000); setMotors(0, 0);
  Serial.println("   Worked in steps 1-2 but weak here? The battery is low: charge it.");

  step("4. Car should TURN LEFT on the spot for 1 second.");
  setMotors(-TEST_SPEED, TEST_SPEED); delay(1000); setMotors(0, 0);

  step("5. Pipe should point LEFT, then CENTER, then RIGHT.");
  pipe.write(SERVO_LEFT);   delay(1000);
  pipe.write(SERVO_CENTER); delay(1000);
  pipe.write(SERVO_RIGHT);  delay(1000);
  pipe.write(SERVO_CENTER); delay(800);
  Serial.println("   Pointing the wrong way? Swap the SERVO_LEFT and SERVO_RIGHT angles.");

  step("6. Pump should run for 1 second (relay clicks). Point the pipe somewhere safe!");
  pump(true); delay(1000); pump(false);
  Serial.println("   Pump runs constantly or never? Change RELAY_ON to HIGH.");

  Serial.println();
  Serial.println("7. Flame sensors (1 = flame). Hold a candle in front of each sensor:");
}

void loop() {
  Serial.print("   L:");
  Serial.print(digitalRead(PIN_IR_LEFT) == SENSOR_ACTIVE);
  Serial.print("  C:");
  Serial.print(digitalRead(PIN_IR_CENTER) == SENSOR_ACTIVE);
  Serial.print("  R:");
  Serial.println(digitalRead(PIN_IR_RIGHT) == SENSOR_ACTIVE);
  delay(300);
}
