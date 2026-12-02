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
const int PIN_TRIG   = 5;
const int PIN_ECHO   = 19;

// Barrier angles and timing
const int ANGLE_UP   = 90;
const int ANGLE_JAM  = 45;
const int ANGLE_DOWN = 0;
const unsigned long SERVO_STEP_MS = 22;   // ~2 s for 90 degrees (non-blocking)
const unsigned long BLINK_MS      = 500;  // Alternate red lights every 500 ms

// Obstacle sensor (HC-SR04)
const float OBSTACLE_CM              = 100.0f;
const unsigned long OBSTACLE_SAMPLE_MS = 100;
const unsigned long OBSTACLE_PUB_MS    = 1000;
const unsigned long ECHO_TIMEOUT_US    = 30000;
const float TIMEOUT_DIST_CM            = 400.0f;
const int OBSTACLE_AVG_N               = 5;

// Topics (see docs/message-contract.md)
#define BASE "/test/crossing-0/"
const char* TOP_REQ          = BASE "crossing-req";
const char* TOP_TRAIN        = BASE "train-sensor";
const char* TOP_BARRIER      = BASE "barrier-sensor";
const char* TOP_OBSTACLE     = BASE "obstacle-sensor";
const char* TOP_STATUS       = BASE "crossing-status";
const char* TOP_SETPOINT     = BASE "setpoint";
const char* TOP_OVERRIDE     = BASE "override";
const char* TOP_CROSS_ONLINE = BASE "crossing-unit/online";

// ---------- State ----------
WiFiClientSecure net;
PubSubClient mqtt(net);
Servo barrier;

enum State { OPEN, WARNING, LOWERING, SAFE, BLOCKED, FAULT, RAISING };
State state = OPEN;
const char* stateName[] = { "OPEN", "WARNING", "LOWERING", "SAFE", "BLOCKED", "FAULT", "RAISING" };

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

unsigned long lastObsSampleMs = 0;
unsigned long lastObsPubMs    = 0;
float distBuf[OBSTACLE_AVG_N] = { 0 };
int distIdx   = 0;
int distCount = 0;
float avgDistCm = TIMEOUT_DIST_CM;
bool obstacle   = false;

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
  publishJson(TOP_STATUS, d, true);   // crossing-status is retained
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

void updateObstacleSensor() {
  unsigned long now = millis();
  if (now - lastObsSampleMs >= OBSTACLE_SAMPLE_MS) {
    lastObsSampleMs = now;

    digitalWrite(PIN_TRIG, LOW);
    delayMicroseconds(2);
    digitalWrite(PIN_TRIG, HIGH);
    delayMicroseconds(10);
    digitalWrite(PIN_TRIG, LOW);

    unsigned long dur = pulseIn(PIN_ECHO, HIGH, ECHO_TIMEOUT_US);
    float distCm = (dur == 0) ? TIMEOUT_DIST_CM : (dur * 0.0343f / 2.0f);

    distBuf[distIdx] = distCm;
    distIdx = (distIdx + 1) % OBSTACLE_AVG_N;
    if (distCount < OBSTACLE_AVG_N) distCount++;

    float sum = 0.0f;
    for (int i = 0; i < distCount; i++) sum += distBuf[i];
    avgDistCm = sum / distCount;

    bool newObstacle = (avgDistCm < OBSTACLE_CM);
    if (newObstacle != obstacle) {
      obstacle = newObstacle;
      int rounded = (int)roundf(avgDistCm);
      if (obstacle) {
        Serial.printf("[cycle %d] OBSTACLE detected (avg %d cm)\n", cycleNo, rounded);
      } else {
        Serial.printf("[cycle %d] obstacle cleared (avg %d cm)\n", cycleNo, rounded);
      }
    }
  }

  if (now - lastObsPubMs >= OBSTACLE_PUB_MS) {
    lastObsPubMs = now;
    JsonDocument d;
    d["distance_cm"] = (int)roundf(avgDistCm);
    d["obstacle"] = obstacle;
    publishJson(TOP_OBSTACLE, d, false);
  }
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED1, OUTPUT);
  pinMode(PIN_LED2, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_JAM, INPUT_PULLUP);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  digitalWrite(PIN_TRIG, LOW);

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
  updateObstacleSensor();

  // WARNING -> LOWERING after warning_s
  if (state == WARNING && (millis() - stateStartMs) >= (unsigned long)warningS * 1000UL) {
    Serial.printf("[cycle %d] DECISION: warning elapsed -> LOWERING barrier\n", cycleNo);
    setState(LOWERING);
    publishBarrier("moving");
  } else if (state == LOWERING) {
    // LOWERING -> SAFE / BLOCKED (if down confirmed) or FAULT (if timeout_s expires)
    if (isBarrierDown()) {
      publishBarrier("down");
      if (obstacle) {
        Serial.printf("[cycle %d] DECISION: barrier down + obstacle -> BLOCKED\n", cycleNo);
        setState(BLOCKED);
        publishStatus("fault", "obstacle_on_track");
      } else {
        Serial.printf("[cycle %d] DECISION: barrier confirmed down -> SAFE\n", cycleNo);
        setState(SAFE);
        publishStatus("safe");
      }
    } else if ((millis() - stateStartMs) >= (unsigned long)timeoutS * 1000UL) {
      Serial.printf("[cycle %d] DECISION: barrier timeout (jam=%s) -> FAULT\n",
                    cycleNo, isJammed() ? "ON" : "OFF");
      setState(FAULT);
      publishStatus("fault", "barrier_timeout");
    }
  } else if (state == SAFE) {
    if (obstacle) {
      Serial.printf("[cycle %d] DECISION: obstacle appeared in SAFE -> BLOCKED\n", cycleNo);
      setState(BLOCKED);
      publishStatus("fault", "obstacle_on_track");
    }
  } else if (state == BLOCKED) {
    if (!obstacle) {
      Serial.printf("[cycle %d] DECISION: obstacle cleared in BLOCKED -> SAFE\n", cycleNo);
      setState(SAFE);
      publishStatus("safe");
    }
  } else if (state == RAISING && servoAngle >= ANGLE_UP) {
    // RAISING -> OPEN once barrier reaches 90 deg
    Serial.printf("[cycle %d] DECISION: barrier confirmed up -> OPEN\n", cycleNo);
    publishBarrier("up");
    setState(OPEN);
    publishStatus("open");
  }
}
