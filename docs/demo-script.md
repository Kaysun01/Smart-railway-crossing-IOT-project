# Demo Script – Smart Railway Crossing

The professor asked to see: **(1) one complete automatic cycle, (2) one dashboard-initiated change, (3) one fault and recovery**, and to **trace** reading → decision → message → actuator → measured outcome using the dashboard or logs.

---

## Before the demo (10 minutes earlier)

- [ ] Laptop charged, internet working (test with the university WiFi).
- [ ] Open **Track Unit** and **Crossing Unit** Wokwi links in **two separate windows**, side by side. Keep both **visible** the whole time.
- [ ] Open the **dashboard** (`.../nodered/dashboard/railway`) in a third window or on a second screen.
- [ ] Start **Crossing Unit first**, then **Track Unit**. Wait for `MQTT connecting... connected` in both.
- [ ] Dashboard shows both units **ONLINE**, signal **RED**, crossing **OPEN**, obstacle **CLEAR**.
- [ ] JAM switch **off**, obstacle distance **above 100 cm**.
- [ ] Warning slider at **8 s**, timeout at **5 s**.
- [ ] Backup video ready to play if anything fails.

Tip: Wokwi's network can be slow to connect. Start the simulations early and don't restart them during the demo.

---

## Scenario 1 – Complete automatic cycle (~1 min)

| Do | Point at / say |
|---|---|
| Press **A**, wait ~1 s, press **B** | "Two track sensors detect the train. From the time between them the track unit calculates speed and arrival time." Point at the train speed and ETA on the dashboard. |
| (automatic) | "The track unit asks the crossing unit to close, over MQTT. The signal stays red." |
| Lights flash, buzzer, barrier comes down | "The crossing warns the road for 8 seconds, then lowers the barrier." |
| Crossing state → **SAFE**, signal → **GREEN** | "The crossing checks the barrier is really down and no car is on the tracks. Only then it reports safe, and only then the train gets green." |
| Press **X** | "Exit sensor: the train has left. Barrier up, lights off, signal back to red." |
| Scroll the **event log** | "Here is the full trace: sensor reading, decision, request message, barrier response, measured result." |

---

## Scenario 2 – Dashboard-initiated change (~1 min)

| Do | Point at / say |
|---|---|
| Move **Warning time** slider to **12 s** | "The operator changes the warning time. The dashboard sends a setpoint message to the crossing unit." Point at "Setpoints sent". |
| Press **A**, then **B** | "Next train." |
| Wait for the barrier | Point at **Measured warning time**: "The measured warning is now about 12 seconds instead of 8. That's the measured result of the change." |
| Press **X**, slider back to **8 s** | |

Optional extra: press **Force close** → the barrier closes with no train (manual override). Note the signal stays red, because there is no train cycle. Then press **Release**.

Note: Wokwi sometimes runs slower than real time (see the % at the top of the simulation). Then the measured time is a bit longer than the setpoint. If asked: "the simulation clock runs slower than real time; on real hardware it would match."

---

## Scenario 3 – Fault and recovery (~1.5 min)

**3A. Barrier stuck**

| Do | Point at / say |
|---|---|
| Flip the **JAM** switch **on** | "We simulate a stuck barrier." |
| Press **A**, then **B** | |
| Barrier stops at **45°** | "The barrier can't go down. The crossing waits 5 seconds for the 'down' confirmation..." |
| Crossing state → **FAULT (barrier_timeout)**, signal stays **RED** | "...no confirmation, so it reports a fault. The train is held at red. The alarm is on the dashboard." |
| Flip **JAM off**, press **Reset fault** | "A technician fixes the barrier; the operator resets the fault." |
| Barrier goes down → **SAFE** → **GREEN** | "The system retries, confirms, and the train can go." |
| Press **X** | |

**3B. Car on the tracks (bonus, shows sensor processing)**

| Do | Point at / say |
|---|---|
| Press **A**, then **B**, wait for **GREEN** | |
| Click the ultrasonic sensor, drag the distance **below 100 cm** | "A car stops on the tracks. The ultrasonic sensor averages 5 readings and compares them to a 100 cm threshold." |
| Obstacle → **OBSTACLE**, signal → **RED** | "Obstacle detected, so the crossing is no longer safe. The train gets red immediately." |
| Drag the distance **above 100 cm** | "The car leaves..." |
| Signal → **GREEN** automatically | "...and the system recovers by itself, because the sensor can see the problem is gone." |
| Press **X** | |

---

## If something goes wrong during the demo

- A unit shows **OFFLINE**: wait 10–20 s, it reconnects on its own. Say: "This also shows the fail-safe: while it's offline, the train stays red."
- Nothing happens after pressing a key: click on the Track Unit simulation first (it needs keyboard focus).
- Wokwi or the server is down: play the **backup video**.

---

## Backup video script (2–3 minutes, screen recording)

Record the screen with both Wokwi windows and the dashboard visible. Narrate in English.

| Time | Show | Say |
|---|---|---|
| 0:00–0:20 | All three windows | "This is our Smart Railway Crossing. The left unit watches the track, the right unit controls the road barrier, and they coordinate over MQTT. The dashboard is the control room." |
| 0:20–1:00 | Scenario 1 | Short version of the scenario 1 lines. |
| 1:00–1:30 | Scenario 2 | Slider to 12 s, show measured warning time. |
| 1:30–2:10 | Scenario 3A | JAM, fault, reset, recovery. |
| 2:10–2:40 | Scenario 3B | Obstacle, red, clear, green. |
| 2:40–3:00 | Event log | "Every step is traced in the event log. The main rule: when in doubt, the train stays at red." |

On a Mac: `Cmd + Shift + 5` → "Record Entire Screen" (or a selected area) → Options → Microphone on.
