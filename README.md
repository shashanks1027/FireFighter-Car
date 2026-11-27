# Fire-Fighting Robot Car

An Arduino UNO R4 Minima car that patrols, finds a flame with three IR flame sensors, drives up to it, aims a water pipe with a servo and sprays it out with a small pump.

## Hardware

| Part | Notes |
|---|---|
| Arduino UNO R4 Minima | Powered from the battery through VIN; its 5V pin feeds the breadboard |
| L298N motor driver | Left motors on OUT1/OUT2, right motors on OUT3/OUT4 |
| 4 × BO gear motors | Front + rear on each side share one L298N channel |
| SG90 / MG90S servo | Aims the water pipe (D9) |
| 5V relay module + 3–6V submersible pump | Relay IN on D3 (active-LOW), 1N4007 diode across the pump |
| 3 × IR flame sensors | Center A0, left A1, right A2 |
| 2 × 18650 Li-ion (7.4V) + 5A switch | Single main power switch |
| 470–1000µF 16V capacitor | Across the bottom breadboard rails, near the servo |

Full wiring (44 wires, with wire colours) is in [`wiring/Robot_Car_Wiring.xlsx`](wiring/Robot_Car_Wiring.xlsx). The main list is also in [`wiring/All_Connections.csv`](wiring/All_Connections.csv) so you can read it on GitHub.

### Pin map

| Pin | Connects to |
|---|---|
| D2 / D4 | L298N IN1 / IN2 (left direction) |
| D5 (PWM) | L298N ENA (left speed) |
| D6 (PWM) | L298N ENB (right speed) |
| D7 / D8 | L298N IN3 / IN4 (right direction) |
| D3 | Relay IN (pump) |
| D9 | Servo signal |
| A0 / A1 / A2 | Center / left / right flame sensor |

## Sketches

| Folder | What it does |
|---|---|
| [`HardwareTest/`](HardwareTest/HardwareTest.ino) | Run first, wheels off the ground. Tests each side, all four wheels, a turn, the servo, the pump, then prints the flame sensors live |
| [`FireFighterCar/`](FireFighterCar/FireFighterCar.ino) | Main program |

### How the main program behaves

1. **Patrol:** drives forward 5 s, then stops and watches 15 s, and repeats. It looks for flames the whole time.
2. **Flame on one side:** turns on the spot toward it until the center sensor sees it.
3. **Flame ahead:** drives straight at it for `APPROACH_MS` (1 s), stops, aims the pipe, then starts the pump and sweeps until the flame is out (8 s safety limit).
4. **After spraying:** watches 15 s for the flame to return, then keeps patrolling.

All movements drive all four wheels together at full power (255). The servo and pump are never started at the same moment, because together they would overload the Arduino's 5V regulator.

## Uploading

1. Arduino IDE → Boards Manager → install **Arduino UNO R4 Boards**, then select **Arduino UNO R4 Minima**.
2. Switch the car's battery **OFF** and connect a USB-C data cable.
3. Upload **HardwareTest**, open the Serial Monitor at 115200 baud, switch the battery ON and press RESET.
4. Fix any settings the test points out (`LEFT_REVERSED`, `RIGHT_REVERSED`, `RELAY_ON`, `SENSOR_ACTIVE`) in **both** sketches, then upload **FireFighterCar**.

If an upload fails with `dfu-util ... exit status 74`, close the Serial Monitor, double-tap RESET (the L LED fades in and out) and upload again.

## Settings worth tuning

| Setting | Default | Meaning |
|---|---|---|
| `PATROL_DRIVE_MS` / `PATROL_WAIT_MS` | 5000 / 15000 | Patrol drive and watch times |
| `PATROL_TURN_MS` | 0 | Turn after each drive so the car heads a new way |
| `APPROACH_MS` | 1000 | How long to drive toward a flame before spraying |
| `PATROL_SPEED`, `FORWARD_SPEED`, `TURN_SPEED` | 255 | Motor power (0–255) |

## Safety

Test with a candle in a metal tin, keep a hand on the power switch, and never charge both 18650 cells together on a single-cell charger.
