# Smart Railway Crossing – IoT Project

## What is this, in simple words?

Imagine a place where a railway line crosses a road. When a train is coming, cars must be stopped: red lights flash, a bell rings, and a barrier comes down across the road. Only when the road is really closed is it safe for the train to pass.

This project builds a **small, smart version of that crossing**, fully in a computer simulation (no real hardware needed):

- One small computer watches the **railway**. It notices a train coming, works out how fast it is and when it will arrive, and controls the **train's traffic light** (red / green).
- A second small computer controls the **road side**: flashing lights, a buzzer and the **barrier**. It also checks that the barrier really came down and that **no car is stuck on the tracks**.
- The two computers **talk to each other over the internet**. The train only gets a green light after the road side confirms "the crossing is safe".
- If something goes wrong (the barrier gets stuck, or a car is on the tracks), the train **keeps a red light** and an alarm shows on a **control screen (dashboard)**. An operator can watch everything live, change settings and fix problems from there.

The main rule of the whole system: **when in doubt, the train stays at red.**

---

## How it is built

| Part | What it does | Folder |
|---|---|---|
| **Track unit** (Subsystem A) | Two track sensors detect the train, calculate speed and arrival time, ask the crossing to close, control the train signal | `track-unit/` |
| **Crossing unit** (Subsystem B) | Flashing lights, buzzer, barrier (servo motor) with "barrier down" check, ultrasonic obstacle sensor for cars on the tracks | `crossing-unit/` |
| **MQTT broker** | The "post office" on the internet that passes messages between the units and the dashboard | `fridge.verymad.net:8883` |
| **Dashboard** (Node-RED, FlowFuse Dashboard 2.0) | Live status, measured results, operator controls (setpoints, force close, reset), event log | `node-red/` |
| **Documentation** | Message contract, plain-language explanation, demo script, final review | `docs/` |

Both units are ESP32 microcontrollers simulated in **Wokwi** (runs in the web browser).

### What happens when a train comes
1. Track sensor A, then sensor B detect the train → speed and arrival time are calculated.
2. The track unit asks the crossing unit to **close**.
3. Lights flash and the buzzer sounds (warning time, default 8 s), then the barrier comes down.
4. The crossing unit checks: barrier really down **and** no car on the tracks → reports **"safe"**.
5. Only then the train signal turns **green**.
6. The exit sensor sees the train has left → barrier goes up, lights stop, signal back to **red**.

### What happens when something goes wrong
- **Barrier stuck** (JAM switch): barrier stops halfway, no "down" confirmation within 5 s → **fault**, train stays red. The operator presses **Reset fault** on the dashboard after fixing it.
- **Car on the tracks** (obstacle sensor < 100 cm): crossing reports **fault (obstacle)**, train stays red. When the car leaves, it becomes **safe again automatically**.
- **A unit loses connection**: the train signal goes red on its own (fail-safe).

All messages are listed in [`docs/message-contract.md`](docs/message-contract.md).

---

## Run the simulation (Wokwi)

- Track Unit (Subsystem A): https://wokwi.com/projects/482329267084224513
- Crossing Unit (Subsystem B): https://wokwi.com/projects/482331345381099521

How to run:
1. Open both links in **two separate browser windows side by side** (not tabs – hidden tabs run slower).
2. Start the **Crossing Unit first**, then the **Track Unit** (green play button). Wait until both serial monitors show `MQTT connecting... connected`.
3. Click on the Track Unit simulation, press key **A**, then key **B** about 1 s later → train detected, crossing closes, signal turns green.
4. Press key **X** → train has passed, barrier goes up, signal back to red.
5. **Barrier fault test:** flip the **JAM** slide switch on the Crossing Unit before step 3 → barrier stops at 45°, fault, signal stays red. Flip JAM off and press **Reset fault** on the dashboard (or publish `{"cmd":"reset"}` to `/test/crossing-0/override`).
6. **Obstacle test:** while the signal is green, click the **ultrasonic sensor** on the Crossing Unit and drag the distance **below 100 cm** → signal turns red (car on the tracks). Drag it back **above 100 cm** → green again automatically.

Note: if you change code in the repo, copy it into the Wokwi project too (Wokwi does not sync with GitHub).

## Dashboard
Import `node-red/railway-dashboard.json` into Node-RED (FlowFuse Dashboard 2.0). Page: `.../nodered/dashboard/railway`.

## More documentation
- [`docs/explanation.md`](docs/explanation.md) – how everything works, in plain words, and who presents which part
- [`docs/demo-script.md`](docs/demo-script.md) – step-by-step demo and video script
- [`docs/final-review.md`](docs/final-review.md) – requirements check and the list of things still to fix or check
- [`docs/message-contract.md`](docs/message-contract.md) – all MQTT topics and messages

University of Debrecen – IoT course project.
