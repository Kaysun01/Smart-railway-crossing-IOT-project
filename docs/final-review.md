# Final Review – Smart Railway Crossing

Status as of 2 December 2026. Deadline: **10 December 2026**.

---

## 1. Requirements check

| Professor's requirement | How we meet it | Status |
|---|---|---|
| At least two independent subsystems communicating over the internet | Track unit + crossing unit (2 ESP32s in Wokwi) via MQTT broker over TLS | ✅ Tested |
| Sensing and processing (filter / threshold) | Speed + ETA from 2 track sensors; false-detection and glitch filters; ultrasonic obstacle sensor with 5-sample moving average and 100 cm threshold | ✅ Tested |
| Exchange of measurements, requests, commands, status | train-sensor, crossing-req, barrier-sensor, crossing-status, obstacle-sensor, signal-status, setpoint, override, online/offline | ✅ Tested |
| Sensor on one subsystem triggers action on another | Track sensors → crossing closes the barrier | ✅ Tested |
| Measurement confirms physical result; continue / stop / fault | Barrier-down check + obstacle check → safe / fault (timeout) / blocked (obstacle) | ✅ Tested |
| Dashboard: live readings, status, actuator state, faults | Node-RED FlowFuse Dashboard 2.0 flow (`node-red/railway-dashboard.json`) | ⏳ **Built, not yet tested live** |
| Operator changes setpoint / manual override, sees measured result | Warning time + timeout sliders, Force close / Release / Reset buttons, measured warning and lowering time | ⏳ **Built, not yet tested live** |
| Demo: automatic cycle / dashboard change / fault + recovery | Scenarios 1 and 3 tested on the devices; scenario 2 needs the dashboard | ✅ / ⏳ / ✅ |
| Trace reading → decision → message → actuator → outcome | Serial logs on both units + dashboard event log | ✅ Logs / ⏳ Dashboard |

**Verdict:** the device side is complete and working. The **dashboard is the only blocking item**.

---

## 2. Must do before the demo (blocking)

1. **Import and test the dashboard** on the Node-RED server.
   - After import, connect the "Railway Crossing" page to our existing dashboard base, and delete the imported "Railway base".
   - Check the MQTT connection (green "connected" under the MQTT nodes). If it fails, switch the nodes to our existing broker config.
   - Test all widgets, both sliders and all 3 buttons.
2. **Run all 3 demo scenarios end to end with the dashboard** (see `docs/demo-script.md`).
3. **Record the backup video.**
4. **Slides** (to be decided at the team meeting).
5. **Every member reads `docs/explanation.md`** and learns their part.

---

## 3. To fix or check later (not blocking)

| # | Item | Why it matters | Suggested fix | Owner |
|---|---|---|---|---|
| 1 | ETA can be shorter than warning + lowering time (e.g. ETA 7 s, warning 8 s + 2 s lowering) | In reality the train would arrive before the barrier is down (our signal stays red, so still safe, but not realistic) | Increase `B_TO_CROSSING_M` in the track unit, or make the crossing use a shorter warning when ETA is short | Track/Crossing |
| 2 | Unit clocks (`ts`) differ by a few seconds up to ~20 s | Timestamps in messages don't line up | Dashboard already uses the receive time. Optional: wait for NTP sync before "ready" | Both units |
| 3 | Measured warning time differs from setpoint when Wokwi runs below 100% speed | Could confuse in the demo | Explain it (see demo script) or measure using the units' own clocks | Dashboard |
| 4 | Firmware accepts any setpoint > 0 (e.g. timeout 1 s causes false faults) | A wrong setpoint could break the demo | Add limits in the crossing unit: warning 3–15 s, timeout 3–10 s (the dashboard sliders already use these limits) | Crossing |
| 5 | Possible conflict between buzzer (`tone`) and servo library on ESP32 | Buzzer silent or servo jitter | Check during rehearsal; if needed use `ledcWriteTone` on a separate channel | Crossing |
| 6 | MQTT publishes are QoS 0 (PubSubClient limitation) | A message can be lost | Already mitigated: retained crossing-status, exit message as backup for open, fail-safe red. Optional: switch to a library with QoS 1 publish | MQTT |
| 7 | One "open" request seemed missing in the web MQTT client once | Could be a client display issue | Check in the dashboard event log during rehearsal | MQTT |
| 8 | TLS without certificate check (`setInsecure()`) | Fine for simulation, not for real use | Mention it if asked; real system would add the server's CA certificate | MQTT |
| 9 | Stale retained test messages on the broker | Old test messages can appear on startup | Publish an empty retained message to that topic to clear it | MQTT |
| 10 | Wokwi does not sync with GitHub | Repo and Wokwi code can drift apart | After any code change, copy it into Wokwi and save | Everyone |
| 11 | Wokwi network sometimes slow (WiFi takes long to connect) | Demo delay | Start simulations early; keep backup video | Demo |
| 12 | "Force close" uses cycle 0, so the train signal never turns green for it | Intended (no train), but may raise a question | Explain: manual close is for maintenance, not for trains | Dashboard |
| 13 | Distances are scaled down (50 m sensor gap, 400 m to crossing) | Speeds look high when pressing keys quickly | Fine for demo; mention it's scaled | Track |

---

## 4. Honest assessment

- **Strong points:** real coordination between two units (request → approve → act → confirm), a fail-safe design that is easy to defend, three different failure cases (barrier stuck, car on tracks, connection loss), and full traceability in the logs.
- **Weak points:** the track sensors are buttons (simple digital inputs); the dashboard is not yet proven on the server; the slides are not done.
- **Main risk on 10 December:** network or server problems during the live demo → have the backup video ready.
