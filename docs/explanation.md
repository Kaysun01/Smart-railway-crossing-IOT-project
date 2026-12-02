# How the Smart Railway Crossing Works – Plain-Language Explanation

This document is for every team member. Read it fully once, then focus on **your part** (see "Who presents what" at the end).

---

## 1. The idea in one paragraph

A railway crossing must stop cars before a train arrives. We built two small computers (ESP32 boards, simulated in Wokwi): one watches the **track**, one controls the **road side**. They talk through the internet using **MQTT**. The train only gets a green signal after the road side **proves** the crossing is safe: barrier down and no car on the tracks. If anything is wrong or a message is missing, the train **stays at red**. A **dashboard** shows everything live and lets an operator change settings and fix faults.

---

## 2. The parts

### Track unit (Subsystem A) – "the railway side"
- **Sensor A and Sensor B** (keys A and B in Wokwi): two track sensors 50 m apart. The time between them gives the **train speed**. The distance to the crossing (400 m) gives the **arrival time (ETA)**.
- **Exit sensor** (key X): the train has left the crossing.
- **Train signal**: red LED and green LED.
- **Filtering / checks:**
  - Button "debounce": ignores tiny electrical bounces of a button press.
  - If B does not follow A within 10 s → ignored as a **false detection**.
  - If B follows A in less than 0.2 s → impossible speed → ignored as a **sensor glitch**.
- **Its states:** IDLE (no train) → MEASURING (after sensor A) → WAIT_SAFE (asked crossing to close, waiting) → CLEARED (green signal) → back to IDLE after the exit sensor.

### Crossing unit (Subsystem B) – "the road side"
- **Two red lights** flashing alternately, and a **buzzer** during the warning.
- **Barrier** = servo motor: 90° = up, 0° = down. Moves slowly (about 2 s).
- **Barrier-down check:** the barrier counts as "down" only when it reached 0° **and** the JAM switch is off.
- **JAM switch** (slide switch): simulates a **stuck barrier**. With JAM on, the barrier stops at 45° and never confirms "down".
- **Obstacle sensor** (ultrasonic HC-SR04): looks across the road for a **car stuck on the tracks**.
  - Measures distance 10 times per second.
  - Takes the **average of the last 5 readings** (filter, removes random jumps).
  - Average **below 100 cm = obstacle** (threshold).
  - Sends the distance to the dashboard every second.
- **Its states:** OPEN → WARNING → LOWERING → SAFE, plus BLOCKED (car on tracks), FAULT (barrier stuck) and RAISING.

### MQTT broker – "the post office"
- The units never talk directly. Each one **publishes** (sends) messages to a **topic** (like a mailbox name) and **subscribes** (listens) to topics it cares about.
- Our broker: `fridge.verymad.net`, port 8883, encrypted (TLS), no password, each device needs its own name (client ID).
- All our topics start with `/test/crossing-0/`. Full list: `docs/message-contract.md`.

### Dashboard (Node-RED) – "the control room"
- **Live status:** train, barrier, crossing state, train signal, obstacle sensor, and whether each unit is online. Green = OK, orange = in progress, red = problem.
- **Measured results:** how long the warning actually lasted and how long the barrier took to come down. Shows the effect of the operator's changes.
- **Operator control:** sliders for **warning time** and **barrier timeout** (setpoints); buttons **Force close**, **Release** and **Reset fault** (manual override).
- **Event log:** every message, newest first, with the time it arrived. Used to **trace** one train from first sensor to final result.

---

## 3. One train, step by step (the normal cycle)

| Step | What happens | Message |
|---|---|---|
| 1 | Sensor A, then B see the train. Track unit calculates e.g. 90 km/h, ETA 16 s. | `train-sensor` {"event":"approach"} |
| 2 | Track unit asks the crossing to close. Signal stays red. | `crossing-req` {"req":"close"} |
| 3 | Crossing: lights flash, buzzer on. | `crossing-status` "warning" |
| 4 | After the warning time (8 s) the barrier starts moving. | `barrier-sensor` "moving" |
| 5 | Barrier reaches the bottom and the check passes, and no obstacle. | `barrier-sensor` "down", `crossing-status` "safe" |
| 6 | Track unit receives "safe" for **this** train → signal **green**. | `signal-status` "green" |
| 7 | Exit sensor: train gone. Track asks to open, signal red. | `train-sensor` "exit", `crossing-req` "open" |
| 8 | Barrier goes up, lights off. | `barrier-sensor` "up", `crossing-status` "open" |

This is the professor's chain: **reading → decision → message → actuator → measured result.**

---

## 4. When something goes wrong

**A. Barrier stuck (JAM)**
- Barrier stops at 45°. No "down" confirmation within the timeout (5 s).
- Crossing reports `fault` with reason `barrier_timeout`. Lights keep flashing. Train stays red.
- Operator fixes it (JAM off) and presses **Reset fault** → crossing retries lowering → "safe" → green.

**B. Car on the tracks (obstacle)**
- Obstacle sensor average drops below 100 cm.
- Crossing reports `fault` with reason `obstacle_on_track` → train stays (or goes back to) red.
- When the car leaves, crossing reports "safe" **automatically** → green. No reset needed, because the problem solved itself.

**C. A unit loses connection**
- Each unit tells the broker in advance: "if I disappear, announce me as **offline**" (this is called a **last will** message).
- If the crossing unit goes offline or the track unit loses the internet, the signal goes **red**.
- The crossing state is **retained** at the broker (the broker remembers the latest one), so a unit that reconnects immediately learns the current state.

**D. A message is lost**
- The barrier also opens when it hears the train's **exit** message, not only the "open" request. Two independent ways = safety backup.

---

## 5. Why it is designed this way (good answers for questions)

- **Why can't the track unit just turn green after a fixed time?** Because time does not prove safety. Only a **measurement** (barrier down + road clear) proves it. That is the feedback the professor asked for.
- **Why two units instead of one?** In reality the track sensors and the crossing are far apart and run independently. They must coordinate over a network, which is the core of IoT.
- **What if the internet fails?** The system fails **safe**: no "safe" message means red.
- **Why average the obstacle readings?** Single ultrasonic readings can jump randomly. Averaging removes these jumps so one bad reading doesn't stop a train.
- **Why does the obstacle fault clear itself, but the barrier fault needs a reset?** A car leaving is visible to the sensor. A stuck barrier is a mechanical problem that a person must check before the system tries again.
- **Why a train number (cycle) in every message?** So an old "safe" from a previous train can never turn the signal green for a new train.
- **Is it secure?** The connection is encrypted (TLS). For the simulation we don't verify the server certificate; a real system would.

---

## 6. Simple glossary

- **ESP32**: a small, cheap computer chip with WiFi, used in many IoT devices.
- **Wokwi**: a website that simulates ESP32 boards and electronic parts.
- **MQTT**: a simple messaging method for IoT devices: publish to a topic / subscribe to a topic.
- **Broker**: the server that receives and forwards MQTT messages.
- **Topic**: the "address" of a message, e.g. `/test/crossing-0/crossing-status`.
- **Retained message**: the broker keeps the last message of a topic and gives it to anyone who subscribes later.
- **Last will**: a message the broker sends automatically if a device disconnects unexpectedly.
- **Node-RED**: a visual tool to connect messages to a dashboard.
- **Setpoint**: a setting the operator chooses (e.g. warning time 12 s).
- **Fail-safe**: when something fails, the system goes to the safe state (here: red signal).
- **State machine**: the device is always in one clear "mode" (e.g. WARNING) and moves to the next mode only on specific events.

---

## 7. Who presents what (5 people)

| Person | Part | Must be able to explain |
|---|---|---|
| 1 | Track unit | Sensors A/B/X, speed + ETA calculation, false-detection filters, signal logic, fail-safe red |
| 2 | Crossing unit | Warning → lowering → safe, barrier check, JAM fault + reset, obstacle sensor (average + threshold), BLOCKED state |
| 3 | MQTT / communication | Broker, topics, message contract, retained + last will, cycle number, what happens if messages are lost |
| 4 | Dashboard | Live widgets, setpoint sliders, override buttons, measured results, event log tracing |
| 5 | Demo + intro/summary | Problem statement, architecture picture, runs the live demo (see `docs/demo-script.md`), backup video |

Everyone should be able to describe the **normal cycle (section 3)** and the **fail-safe rule**.
