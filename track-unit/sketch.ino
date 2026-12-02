// ===== TRACK UNIT (Subsystem A) - Railway Level Crossing =====
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <time.h>

// ---------- Settings ----------
const char* WIFI_SSID = "Wokwi-GUEST";
const char* WIFI_PASS = "";
const char* MQTT_HOST = "fridge.verymad.net";
const int   MQTT_PORT = 8883;
const char* CLIENT_ID = "crossing0-track";

// Track layout (scaled down for the demo)
const float SENSOR_GAP_M     = 50.0;   // distance Sensor A -> Sensor B
const float B_TO_CROSSING_M  = 400.0;  // distance Sensor B -> crossing
const unsigned long MAX_AB_MS = 10000; // B must follow A within 10 s, else false detection
const unsigned long MIN_AB_MS = 200;   // faster than this = glitch, ignore

// Pins
const int PIN_A = 32, PIN_B = 33, PIN_EXIT = 25;
const int PIN_RED = 26, PIN_GREEN = 27;

// Topics (see docs/message-contract.md)
#define BASE "/test/crossing-0/"
const char* TOP_TRAIN        = BASE "train-sensor";
const char* TOP_REQ          = BASE "crossing-req";
const char* TOP_STATUS       = BASE "crossing-status";
const char* TOP_SIGNAL       = BASE "signal-status";
const char* TOP_TRACK_ONLINE = BASE "track-unit/online";
const char* TOP_CROSS_ONLINE = BASE "crossing-unit/online";

// ---------- State ----------
WiFiClientSecure net;
PubSubClient mqtt(net);

enum State { IDLE, MEASURING, WAIT_SAFE, CLEARED };
State state = IDLE;
const char* stateName[] = { "IDLE", "MEASURING", "WAIT_SAFE", "CLEARED" };

int cycleNo = 0;
unsigned long tA = 0;
bool signalGreen = false;
bool crossingOnline = false;
unsigned long lastMqttTry = 0;

// ---------- Button with debounce (filters contact noise) ----------
struct Btn { int pin; bool last; bool stable; unsigned long t; };
Btn bA = { PIN_A, HIGH, HIGH, 0 }, bB = { PIN_B, HIGH, HIGH, 0 }, bX = { PIN_EXIT, HIGH, HIGH, 0 };

bool pressed(Btn& b) {
  bool r = digitalRead(b.pin);
  if (r != b.last) { b.last = r; b.t = millis(); }
  if (millis() - b.t > 30 && r != b.stable) {
    b.stable = r;
    if (r == LOW) return true;
  }
  return false;
}

// ---------- Helpers ----------
unsigned long nowTs() {
  time_t t = time(nullptr);
  return (t > 1600000000) ? (unsigned long)t : millis() / 1000;
}

void setState(State s) {
  state = s;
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

void setSignal(bool green, const char* why) {
  signalGreen = green;
  digitalWrite(PIN_GREEN, green ? HIGH : LOW);
  digitalWrite(PIN_RED, green ? LOW : HIGH);
  Serial.printf("[cycle %d] SIGNAL %s (%s)\n", cycleNo, green ? "GREEN" : "RED", why);
  JsonDocument d;
  d["aspect"] = green ? "green" : "red";
  publishJson(TOP_SIGNAL, d, true);
}

// ---------- Incoming messages ----------
void onMessage(char* topic, byte* payload, unsigned int len) {
  String msg;
  for (unsigned int i = 0; i < len; i++) msg += (char)payload[i];
  Serial.printf("  <- %s %s\n", topic, msg.c_str());

  if (strcmp(topic, TOP_CROSS_ONLINE) == 0) {
    crossingOnline = (msg == "online");
    if (!crossingOnline && signalGreen) {
      setSignal(false, "crossing unit offline - fail-safe");
      setState(WAIT_SAFE);
    }
    return;
  }

  if (strcmp(topic, TOP_STATUS) == 0) {
    JsonDocument d;
    if (deserializeJson(d, msg)) return;
    const char* st = d["state"] | "";
    int c = d["cycle"] | -1;

    if (strcmp(st, "safe") == 0 && c == cycleNo && state == WAIT_SAFE) {
      setState(CLEARED);
      setSignal(true, "crossing confirmed safe");
    } else if (strcmp(st, "fault") == 0) {
      Serial.printf("[cycle %d] FAULT from crossing: %s -> train held\n", cycleNo, (const char*)(d["reason"] | "unknown"));
      if (signalGreen) setSignal(false, "crossing fault");
      if (state == CLEARED) setState(WAIT_SAFE);
    }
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

  // Fail-safe: lost connection while green -> go red locally
  if (signalGreen) {
    signalGreen = false;
    digitalWrite(PIN_GREEN, LOW);
    digitalWrite(PIN_RED, HIGH);
    Serial.println("MQTT lost -> SIGNAL RED (fail-safe)");
    if (state == CLEARED) state = WAIT_SAFE;
  }

  if (millis() - lastMqttTry < 3000) return;
  lastMqttTry = millis();
  Serial.print("MQTT connecting... ");
  if (mqtt.connect(CLIENT_ID, NULL, NULL, TOP_TRACK_ONLINE, 1, true, "offline")) {
    Serial.println("connected");
    mqtt.publish(TOP_TRACK_ONLINE, "online", true);
    mqtt.subscribe(TOP_STATUS, 1);
    mqtt.subscribe(TOP_CROSS_ONLINE, 1);
    setSignal(false, "connected");
  } else {
    Serial.printf("failed, rc=%d\n", mqtt.state());
  }
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  pinMode(PIN_A, INPUT_PULLUP);
  pinMode(PIN_B, INPUT_PULLUP);
  pinMode(PIN_EXIT, INPUT_PULLUP);
  pinMode(PIN_RED, OUTPUT);
  pinMode(PIN_GREEN, OUTPUT);
  digitalWrite(PIN_RED, HIGH);   // safe default: red
  digitalWrite(PIN_GREEN, LOW);

  connectWiFi();
  net.setInsecure();             // TLS without certificate check (OK for simulation)
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setBufferSize(512);
  mqtt.setKeepAlive(60);
  Serial.println("Track unit ready. Keys: A = sensor A, B = sensor B, X = exit sensor");
}

// ---------- Main loop ----------
void loop() {
  ensureMqtt();
  mqtt.loop();

  // Sensor A: train first detected
  if (pressed(bA) && state == IDLE) {
    tA = millis();
    Serial.println("Sensor A: train detected, measuring speed...");
    setState(MEASURING);
  }

  // Filter: no Sensor B in time = false detection
  if (state == MEASURING && millis() - tA > MAX_AB_MS) {
    Serial.println("No Sensor B within 10 s -> ignored as false detection");
    setState(IDLE);
  }

  // Sensor B: compute speed + arrival time, request crossing closure
  if (pressed(bB) && state == MEASURING) {
    unsigned long dt = millis() - tA;
    if (dt < MIN_AB_MS) {
      Serial.println("A->B too fast -> sensor glitch, ignored");
      setState(IDLE);
    } else {
      float speed = SENSOR_GAP_M / (dt / 1000.0);          // m/s
      int eta = constrain((int)(B_TO_CROSSING_M / speed), 5, 60);
      cycleNo++;
      Serial.printf("[cycle %d] DECISION: train at %.0f km/h, ETA %d s -> request crossing CLOSE\n",
                    cycleNo, speed * 3.6, eta);

      JsonDocument t;
      t["event"] = "approach";
      t["speed"] = lround(speed * 3.6);
      t["eta"] = eta;
      publishJson(TOP_TRAIN, t);

      JsonDocument r;
      r["req"] = "close";
      r["eta"] = eta;
      publishJson(TOP_REQ, r);

      if (!crossingOnline) Serial.println("WARNING: crossing unit offline - signal stays RED");
      setState(WAIT_SAFE);
    }
  }

  // Exit sensor: train has left the crossing
  if (pressed(bX) && (state == WAIT_SAFE || state == CLEARED)) {
    Serial.printf("[cycle %d] Exit sensor: train passed -> request crossing OPEN\n", cycleNo);
    JsonDocument t;
    t["event"] = "exit";
    publishJson(TOP_TRAIN, t);
    JsonDocument r;
    r["req"] = "open";
    publishJson(TOP_REQ, r);
    setSignal(false, "train passed");
    setState(IDLE);
  }
}
