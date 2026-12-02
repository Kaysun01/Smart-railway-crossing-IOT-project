# Smart Railway Crossing – IoT Project
University of Debrecen – IoT course.

Two independent ESP32 subsystems (simulated in Wokwi) coordinate a railway level crossing over MQTT, with a Node-RED (FlowFuse Dashboard 2.0) dashboard for monitoring and control.

- track-unit/ – Subsystem A: detects the train, computes speed and ETA, controls the train signal
- crossing-unit/ – Subsystem B: flashing lights, buzzer, barrier with "down" confirmation
- node-red/ – dashboard flow export
- docs/ – message contract, explanations, slides

MQTT broker: fridge.verymad.net:8883 (TLS, no login, unique client ID required)
