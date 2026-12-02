# Smart Railway Crossing – IoT Project
University of Debrecen – IoT course.

Two independent ESP32 subsystems (simulated in Wokwi) coordinate a railway level crossing over MQTT, with a Node-RED (FlowFuse Dashboard 2.0) dashboard for monitoring and control.

- track-unit/ – Subsystem A: detects the train, computes speed and ETA, controls the train signal
- crossing-unit/ – Subsystem B: flashing lights, buzzer, barrier with "down" confirmation
- node-red/ – dashboard flow export
- docs/ – message contract, explanations, slides

MQTT broker: fridge.verymad.net:8883 (TLS, no login, unique client ID required)

## Run the simulation (Wokwi)
- Track Unit (Subsystem A): https://wokwi.com/projects/482329267084224513
- Crossing Unit (Subsystem B): https://wokwi.com/projects/482331345381099521

How to run:
1. Open both links in two separate browser windows side by side (not tabs - hidden tabs run slower).
2. Start the Crossing Unit first, then the Track Unit (green play button). Wait until both serial monitors show "MQTT connecting... connected".
3. Click on the Track Unit simulation, press key A, then key B about 1 s later -> train detected, crossing closes, signal turns green.
4. Press key X -> train has passed, barrier goes up, signal back to red.
5. Fault test: flip the JAM slide switch on the Crossing Unit before step 3 -> barrier stops at 45 deg, fault, signal stays red. Flip JAM off and press "Reset fault" on the dashboard (or publish {"cmd":"reset"} to /test/crossing-0/override).

Note: if you change code in the repo, copy it into the Wokwi project too (Wokwi does not sync with GitHub).
