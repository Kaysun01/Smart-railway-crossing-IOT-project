# MQTT Message Contract
All topics start with /test/crossing-0/ . All JSON messages include "cycle" (train number) and "ts" (unix time).

| Topic | From -> To | Example |
|---|---|---|
| train-sensor | Track unit -> all | {"event":"approach","speed":72,"eta":20} / {"event":"exit"} |
| crossing-req | Track unit -> Crossing unit | {"req":"close","eta":20} / {"req":"open"} |
| barrier-sensor | Crossing unit -> all | {"pos":"up" / "moving" / "down"} |
| obstacle-sensor | Crossing unit -> dashboard | {"distance_cm":42,"obstacle":true} |
| crossing-status | Crossing unit -> Track unit, dashboard (retained) | {"state":"open" / "warning" / "safe" / "fault","reason":"barrier_timeout"} |
| signal-status | Track unit -> dashboard (retained) | {"aspect":"red" / "green"} |
| setpoint | Dashboard -> both units | {"warning_s":8,"timeout_s":5} |
| override | Dashboard -> units | {"cmd":"force_close" / "release" / "reset"} |
| track-unit/online, crossing-unit/online | Each unit (retained, last will) | online / offline |

Client IDs: crossing0-track, crossing0-gate
Defaults: warning time 8 s, barrier timeout 5 s.
Fail-safe rule: the train signal is green ONLY after a "safe" message for the current cycle. Missing messages, a fault, or an offline unit keep the signal red.
crossing-status is retained so a unit that reconnects immediately receives the current crossing state. The track unit only accepts 'safe' for its current cycle while waiting, so an old message cannot turn the signal green.
crossing-status "fault" can have reason "barrier_timeout" (needs operator reset) or "obstacle_on_track" (clears automatically when the road is clear).
