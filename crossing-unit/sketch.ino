// ===== CROSSING UNIT (Subsystem B) - Railway Level Crossing =====
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <ESP32Servo.h>
#include <time.h>

// ---------- Settings ----------
const char* WIFI_SSID = "Wokwi-GUEST";
const char* WIFI_PASS = "";
const char* MQTT_HOST = "fridge.verymad.net";
const int   MQTT_PORT = 8883;
const char* CLIENT_ID = "crossing0-gate";

// Pins
const int PIN_SERVO  = 18;
const int PIN_BUZZER = 25;
const int PIN_LED1   = 26;
const int PIN_LED2   = 27;
const int PIN_JAM    = 33;  // Slide switch to GND (INPUT_PULLUP): LOW = JAM ON

// Barrier angles and timing
const int ANGLE_UP   = 90;
const int ANGLE_JAM  = 45;
const int ANGLE_DOWN = 0;
const unsigned long SERVO_STEP_MS = 22;   // ~2 s for 90 degrees (non-blocking)
const unsigned long BLINK_MS      = 500;  // Alternate red lights every 500 ms

// Topics (see docs/message-contract.md)
#define BASE "/test/crossing-0/"
const char* TOP_REQ          = BASE "crossing-req";
const char* TOP_TRAIN        = BASE "train-sensor";
const char* TOP_BARRIER      = BASE "barrier-sensor";
const char* TOP_STATUS       = BASE "crossing-status";
const char* TOP_SETPOINT     = BASE "setpoint";
const char* TOP_OVERRIDE     = BASE "override";
const char* TOP_CROSS_ONLINE = BASE "crossing-unit/online";

// ---------- State ----------
WiFiClientSecure net;
PubSubClient mqtt(net);
Servo barrier;

enum State { OPEN, WARNING, LOWERING, SAFE, FAULT, RAISING };
State state = OPEN;
const char* stateName[] = { "OPEN", "WARNING", "LOWERING", "SAFE", "FAULT", "RAISING" };

int cycleNo = 0;
int warningS = 8;   // Default warning time (seconds)
int timeoutS = 5;   // Default barrier-down timeout (seconds)

int servoAngle = ANGLE_UP;
unsigned long stateStartMs = 0;
unsigned long lastServoMs  = 0;
unsigned long lastBlinkMs  = 0;
unsigned long lastMqttTry  = 0;
bool ledPhase = false;
bool jamPrinted = false;

// ---------- Helpers ----------
unsigned long nowTs() {
  time_t t = time(nullptr);
  return (t > 1600000000) ? (unsigned long)t : millis() / 1000;
}

bool isJammed() {
  return digitalRead(PIN_JAM) == LOW;
}

// Simulated barrier-down sensor: only true when fully down AND not jammed
bool isBarrierDown() {
  return (servoAngle == ANGLE_DOWN) && !isJammed();
}

void setState(State s) {
  state = s;
  stateStartMs = millis();
  if (s == LOWERING) jamPrinted = false;
  if (s != WARNING) noTone(PIN_BUZZER);
  if (s == OPEN) {
    digitalWrite(PIN_LED1, LOW);
    digitalWrite(PIN_LED2, LOW);
  }
  Serial.printf("[cycle %d] state -> %s\n", cycleNo, stateName[s]);
}

void publishJson(const char* topic, JsonDocument& doc, bool retain = false) {
  doc["cycle"] = cycleNo;
  doc["ts"] = nowTs();
  char buf[256];
  size_t n = serializeJson(doc, buf);
  bool ok = mqtt.publish(topic, (const uint8_t*)buf, n, retain);
  Serial.printf("  -> %s %s %s\n", topic, buf, ok ? "" : "(NOT SENT)");
}

void publishStatus(const char* st, const char* reason = nullptr) {
  JsonDocument d;
  d["state"] = st;
  if (reason != nullptr) d["reason"] = reason;
  publishJson(TOP_STATUS, d, false);  // crossing-status is NOT retained
}

void publishBarrier(const char* pos) {
  JsonDocument d;
  d["pos"] = pos;
  publishJson(TOP_BARRIER, d, false);
}

// Start a close sequence (used by both crossing-req "close" and override "force_close")
void startClose(int cycle, const char* source) {
  if (state != OPEN && state != RAISING) {
    Serial.printf("[cycle %d] %s ignored (already in %s)\n", cycle, source, stateName[state]);
    return;
  }
  cycleNo = cycle;
  Serial.printf("[cycle %d] DECISION: %s -> WARNING (%d s)\n", cycleNo, source, warningS);
  setState(WARNING);
  publishStatus("warning");
}

// Start raising the barrier from any state except OPEN
void startOpen(const char* source) {
  if (state == OPEN || state == RAISING) return;
  Serial.printf("[cycle %d] DECISION: %s -> RAISING barrier\n", cycleNo, source);
  setState(RAISING);
  publishBarrier("moving");
}

// ---------- Incoming messages ----------
void onMessage(char* topic, byte* payload, unsigned int len) {
  String msg;
  for (unsigned int i = 0; i < len; i++) msg += (char)payload[i];
  Serial.printf("  <- %s %s\n", topic, msg.c_str());

  JsonDocument d;
  if (deserializeJson(d, msg)) return;

  if (strcmp(topic, TOP_REQ) == 0) {
    const char* req = d["req"] | "";
    int c = d["cycle"] | cycleNo;
    if (strcmp(req, "close") == 0) {
      startClose(c, "crossing-req close");
    } else if (strcmp(req, "open") == 0) {
      startOpen("crossing-req open");
    }
    return;
  }

  if (strcmp(topic, TOP_TRAIN) == 0) {
    const char* ev = d["event"] | "";
    if (strcmp(ev, "exit") == 0) {
      startOpen("train-sensor exit");
    }
    return;
  }

  if (strcmp(topic, TOP_OVERRIDE) == 0) {
    const char* cmd = d["cmd"] | "";
    if (strcmp(cmd, "force_close") == 0) {
      startClose(0, "override force_close");
    } else if (strcmp(cmd, "release") == 0) {
      startOpen("override release");
    } else if (strcmp(cmd, "reset") == 0) {
      if (state == FAULT) {
        Serial.printf("[cycle %d] DECISION: override reset -> LOWERING (retry timeout %d s)\n",
                      cycleNo, timeoutS);
        setState(LOWERING);
        publishBarrier("moving");
      } else {
        Serial.printf("[cycle %d] override reset ignored (not in FAULT)\n", cycleNo);
      }
    }
    return;
  }

  if (strcmp(topic, TOP_SETPOINT) == 0) {
    if (d["warning_s"].is<int>()) {
      int w = d["warning_s"];
      if (w > 0) warningS = w;
    }
    if (d["timeout_s"].is<int>()) {
      int t = d["timeout_s"];
      if (t > 0) timeoutS = t;
    }
    Serial.printf("[cycle %d] SETPOINT updated: warning_s=%d, timeout_s=%d\n",
                  cycleNo, warningS, timeoutS);
  }
}

// ---------- Connections ----------
void connectWiFi() {
  Serial.print("WiFi connecting");
  WiFi.begin(WIFI_SSID, WIFI_PASS, 6);
  while (WiFi.status() != WL_CONNECTED) { delay(250); Serial.print("."); }
  Serial.println(" connected");
  configTime(0, 0, "pool.ntp.org");
}

void ensureMqtt() {
  if (mqtt.connected()) return;
  if (millis() - lastMqttTry < 3000) return;
  lastMqttTry = millis();

  Serial.print("MQTT connecting... ");
  if (mqtt.connect(CLIENT_ID, NULL, NULL, TOP_CROSS_ONLINE, 1, true, "offline")) {
    Serial.println("connected");
    mqtt.publish(TOP_CROSS_ONLINE, "online", true);
    mqtt.subscribe(TOP_REQ, 1);
    mqtt.subscribe(TOP_TRAIN, 1);
    mqtt.subscribe(TOP_SETPOINT, 1);
    mqtt.subscribe(TOP_OVERRIDE, 1);
  } else {
    Serial.printf("failed, rc=%d\n", mqtt.state());
  }
}

// ---------- Outputs (non-blocking) ----------
void updateLightsAndBuzzer() {
  if (state == OPEN) return;

  if (millis() - lastBlinkMs >= BLINK_MS) {
    lastBlinkMs = millis();
    ledPhase = !ledPhase;
    digitalWrite(PIN_LED1, ledPhase ? HIGH : LOW);
    digitalWrite(PIN_LED2, ledPhase ? LOW : HIGH);

    // Buzzer beeps only in WARNING state
    if (state == WARNING) {
      if (ledPhase) tone(PIN_BUZZER, 1000);
      else          noTone(PIN_BUZZER);
    }
  }
}

void updateServo() {
  if (millis() - lastServoMs < SERVO_STEP_MS) return;
  lastServoMs = millis();

  if (state == LOWERING) {
    int targetAngle = isJammed() ? ANGLE_JAM : ANGLE_DOWN;
    if (servoAngle > targetAngle) {
      servoAngle--;
      barrier.write(servoAngle);
    } else if (isJammed() && servoAngle == ANGLE_JAM && !jamPrinted) {
      Serial.printf("[cycle %d] barrier stuck at 45 deg (JAM)\n", cycleNo);
      jamPrinted = true;
    }
  } else if (state == RAISING && servoAngle < ANGLE_UP) {
    servoAngle++;
    barrier.write(servoAngle);
  }
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED1, OUTPUT);
  pinMode(PIN_LED2, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_JAM, INPUT_PULLUP);

  // Fail-safe startup: lights off, buzzer off, barrier up (OPEN)
  digitalWrite(PIN_LED1, LOW);
  digitalWrite(PIN_LED2, LOW);
  noTone(PIN_BUZZER);
  barrier.attach(PIN_SERVO);
  barrier.write(ANGLE_UP);

  connectWiFi();
  net.setInsecure();  // TLS without certificate check (OK for simulation)
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setBufferSize(512);
  mqtt.setKeepAlive(60);
  Serial.println("Crossing unit ready (OPEN, barrier UP). Slide JAM switch to test fault.");
}

// ---------- Main loop ----------
void loop() {
  ensureMqtt();
  mqtt.loop();

  updateLightsAndBuzzer();
  updateServo();

  unsigned long elapsed = millis() - stateStartMs;

  // WARNING -> LOWERING after warning_s
  if (state == WARNING && elapsed >= (unsigned long)warningS * 1000UL) {
    Serial.printf("[cycle %d] DECISION: warning elapsed -> LOWERING barrier\n", cycleNo);
    setState(LOWERING);
    publishBarrier("moving");
  }

  // LOWERING -> SAFE (if down confirmed) or FAULT (if timeout_s expires)
  if (state == LOWERING) {
    if (isBarrierDown()) {
      Serial.printf("[cycle %d] DECISION: barrier confirmed down -> SAFE\n", cycleNo);
      publishBarrier("down");
      setState(SAFE);
      publishStatus("safe");
    } else if (elapsed >= (unsigned long)timeoutS * 1000UL) {
      Serial.printf("[cycle %d] DECISION: barrier timeout (jam=%s) -> FAULT\n",
                    cycleNo, isJammed() ? "ON" : "OFF");
      setState(FAULT);
      publishStatus("fault", "barrier_timeout");
    }
  }

  // RAISING -> OPEN once barrier reaches 90 deg
  if (state == RAISING && servoAngle >= ANGLE_UP) {
    Serial.printf("[cycle %d] DECISION: barrier confirmed up -> OPEN\n", cycleNo);
    publishBarrier("up");
    setState(OPEN);
    publishStatus("open");
  }
}
