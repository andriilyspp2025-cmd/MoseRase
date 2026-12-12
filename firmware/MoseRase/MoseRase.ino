#include <Arduino.h>
#include <Preferences.h>
#include <esp_arduino_version.h>
#include <atomic>
#include <esp_timer.h>
#include "Control.h"

// Left front, left rear, right front, right rear. Swap a sign after bench testing.
constexpr uint8_t motorPins[] = {16, 17, 18, 19, 21, 22, 23, 25};
constexpr int polarity[] = {1, 1, -1, -1};
constexpr int trimPercent[] = {100, 100, 100, 100};
constexpr uint8_t sensors[] = {32, 33, 34, 35, 39};
constexpr int button = 0;  // Onboard BOOT on ESP32 DevKit
constexpr int frequency = 20000;
constexpr int profiles[] = {108, 153, 202};

enum State { IDLE, BACKGROUND, SWEEP, TEST, RUN };
State state = IDLE;
Preferences prefs;
race::Controller control;
uint32_t started, lastTick, lastPrint, changed, stoppedAt;
uint8_t background, candidate, seen, previousMask, stableBits;
uint8_t centerMask, centerCount, sweepCount;
bool ready, monitor, lastRaw, startEdge, released, storeOK;
int profile = 0;
bool narrowLine = false, tightTurns = false;
constexpr int traceCapacity = 512;
struct Sample { uint32_t ms; int16_t left, right; uint8_t mask; };
Sample trace[traceCapacity];
int nextSample, recorded, pending;

std::atomic<bool> armed{false}, expired{false};
std::atomic<uint32_t> heartbeat{0};
esp_timer_handle_t guardTimer;

void pwm(int i, int value) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(motorPins[i], value);
#else
  ledcWrite(i, value);
#endif
}

void zeroPWM() {
  for (int i = 0; i < 8; ++i) pwm(i, 0);
}

// ESP timer task, not an ISR. No logging or flash writes in this callback.
void guard(void*) {
  if (!armed.load()) return;
  const uint32_t last = heartbeat.load();
  if (uint32_t(millis() - last) > 50 && armed.load()) {
    expired.store(true);
    zeroPWM();
  }
}

void motor(int i, int duty) {
  const int limit = state == TEST ? 90 : profiles[profile];
  int value = duty * polarity[i] * trimPercent[i] / 100;
  int active = 2 * i + (value < 0);
  pwm(active ^ 1, 0);
  pwm(active, expired.load() ? 0 : min(limit, abs(value)));
  if (expired.load()) zeroPWM();
}

void stopAll() {
  armed.store(false);
  zeroPWM();
  state = IDLE;
  stoppedAt = millis();
  released = startEdge = false;
  centerCount = 0;
  pending = 0;
}

uint8_t readSensors() {
  uint8_t raw = 0;
  for (int i = 0; i < 5; ++i) raw |= digitalRead(sensors[i]) << i;
  return raw;
}

void showBits(uint8_t bits) {
  for (int i = 0; i < 5; ++i) Serial.print((bits >> i) & 1);
}

void settings() {
  Serial.print("PWM "); Serial.print(profiles[profile]);
  Serial.print(tightTurns ? " Turns ON" : " Turns OFF");
  Serial.println(narrowLine ? " Narrow ON" : " Narrow OFF");
}

void startRun(uint32_t now) {
  if (!ready || centerCount < 5) {
    Serial.println("Calibrate and hold BFD centered first");
    return;
  }
  control = race::Controller{};
  control.narrow = narrowLine;
  control.tightTurns = tightTurns;
  nextSample = recorded = 0;
  settings();
  Serial.println("RUN");
  started = now;
  state = RUN;
  armed.store(true);
}

void handleCommand(char c, uint8_t raw, uint32_t now) {
  if (c == 'g') startRun(now);
  if (c == 'p') {
    if (!storeOK || prefs.putBool("turns", !tightTurns) != 1)
      Serial.println("NVS write failed. Turns unchanged");
    else tightTurns = !tightTurns;
    settings();
  }
  if (c == 'n') { narrowLine = !narrowLine; settings(); }
  if (c == 'm') monitor = !monitor;
  if (c == 'd') {
    pending = recorded;
    monitor = false;
    Serial.println("ms,mask,left,right");
  }
  if (c == 'c') {
    // Invalidate the previous calibration before a sweep, including across reboot.
    ready = false;
    centerCount = 0;
    background = 255;
    if (!storeOK || prefs.putUChar("bg2", 255) != 1) {
      Serial.println("NVS error. Calibration blocked");
      return;
    }
    state = BACKGROUND;
    started = now;
    candidate = raw;
    Serial.println("Hold still on background");
  }
  if (c >= '1' && c <= '4') {
    state = TEST;
    started = now;
    armed.store(true);
    motor(c - '1', 90);
  }
  if (c == 'a' || c == 'b' || c == 'f') {
    profile = c == 'f' ? 2 : c - 'a';
    settings();
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(button, INPUT_PULLUP);
  for (int pin : sensors) pinMode(pin, INPUT);
  for (int i = 0; i < 8; ++i) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    if (!ledcAttach(motorPins[i], frequency, 8)) {
#else
    if (!ledcSetup(i, frequency, 8)) {
#endif
      Serial.println("PWM error");
      while (true) delay(100);
    }
#if ESP_ARDUINO_VERSION_MAJOR < 3
    ledcAttachPin(motorPins[i], i);
#endif
    pwm(i, 0);
  }
  stopAll();
  esp_timer_create_args_t timer{};
  timer.callback = guard;
  timer.name = "motor_guard";
  if (esp_timer_create(&timer, &guardTimer) != ESP_OK ||
      esp_timer_start_periodic(guardTimer, 10000) != ESP_OK) {
    Serial.println("Motor guard unavailable");
    while (true) delay(100);
  }
  storeOK = prefs.begin("moserase", false);
  background = storeOK ? prefs.getUChar("bg2", 255) : 255;
  tightTurns = storeOK && prefs.getBool("turns", true);
  ready = background <= 31;
  settings();
  Serial.println(ready ? "Ready" : "Calibrate with c");
  Serial.println("m monitor | d dump | n narrow | p turns | c calibrate | 1-4 wheels | a/b/f speed | g go | s stop");
}

void calibrate(uint8_t raw, uint32_t now) {
  if (state == BACKGROUND) {
    if (raw != candidate) {
      stopAll();
      Serial.println("Unstable background. Retry c");
    } else if (now - started >= 500) {
      state = SWEEP;
      started = now;
      seen = previousMask = stableBits = sweepCount = 0;
      Serial.println("Sweep left to right, return to background within 8 s");
    }
    return;
  }
  const uint8_t bits = raw ^ candidate;
  const uint8_t stable = bits & previousMask & stableBits;
  stableBits = previousMask;
  previousMask = bits;
  // An ordered sweep must activate each channel separately from the next one.
  if (sweepCount < 5 && race::position[bits] != race::unknown) {
    uint8_t expected = 1u << sweepCount;
    if ((stable & expected) && !(bits & ~(seen | expected))) {
      seen |= expected;
      ++sweepCount;
    }
  }
  if (now - started >= 8000) {
    stopAll();
    if (seen == 31 && bits == 0 && storeOK && prefs.putUChar("bg2", candidate) == 1) {
      ready = true;
      background = candidate;
      Serial.println("Saved");
    } else {
      Serial.print("Calibration failed. Seen "); showBits(seen); Serial.println();
    }
  }
}

// Read an entire RX batch before allowing motion. Ignore CR/LF from Serial Monitor.
char serialCommand() {
  char command = 0;
  for (int n = 0; n < 256 && Serial.available(); ++n) {
    char c = Serial.read();
    if (c == '\r' || c == '\n') continue;
    if (c == 's' || c == ' ' || command) command = 's';
    else command = c;
  }
  return Serial.available() ? 's' : command;
}

void loop() {
  const uint32_t now = millis();
  const uint32_t elapsed = now - lastTick;
  if (elapsed < race::tickMs) { delay(1); return; }
  lastTick = now;
  heartbeat.store(now);
  const bool down = digitalRead(button) == LOW;
  const char c = serialCommand();
  const bool timeout = expired.exchange(false) || (state != IDLE && elapsed > 50);
  if (timeout || c == 's' || (down && !lastRaw && state != IDLE)) {
    stopAll();
    Serial.println(timeout ? "Control timeout" : "STOP");
    return;
  }

  const uint8_t raw = readSensors();
  const uint8_t mask = ready ? raw ^ background : 0;
  if (state == IDLE) {
    if (elapsed > 50 || mask != centerMask || !race::centered(mask)) centerCount = 0;
    centerMask = mask;
    if (race::centered(mask) && centerCount < 5) ++centerCount;
  }

  // Only an edge that began in released IDLE can start a run. A raw press stops
  // immediately, even if loss or timeout would also stop this tick.
  if (down != lastRaw) {
    lastRaw = down;
    changed = now;
    startEdge = down && released && state == IDLE && !pending;
    if (down) released = false;
  }
  if (!down && now - changed >= 25 && now - stoppedAt >= 50) released = true;
  if (state == IDLE && down && startEdge && now - changed >= 25) {
    startEdge = false;
    startRun(now);
  } else if (state == IDLE && !down && released && c && !pending) {
    handleCommand(c, raw, now);
  }

  if (state == BACKGROUND || state == SWEEP) {
    calibrate(raw, now);
  } else if (state == TEST && now - started >= 350) {
    stopAll();
  } else if (state == RUN) {
    const auto cmd = control.step(mask, profiles[profile], now == started ? race::tickMs : elapsed);
    bool done = cmd.lost || now - started >= 300000UL;
    trace[nextSample] = {now-started, int16_t(done ? 0 : cmd.left), int16_t(done ? 0 : cmd.right), mask};
    nextSample = (nextSample + 1) % traceCapacity;
    if (recorded < traceCapacity) ++recorded;
    if (done) {
      stopAll();
      Serial.println(cmd.lost ? "Line lost" : "Time limit");
    } else {
      for (int i = 0; i < 4; ++i) motor(i, i < 2 ? cmd.left : cmd.right);
    }
  }
  if (state != IDLE) return;
  if (pending) {
    const auto& row = trace[(nextSample + traceCapacity - pending) % traceCapacity];
    Serial.print(row.ms); Serial.print(','); Serial.print(int(row.mask)); Serial.print(',');
    Serial.print(row.left); Serial.print(','); Serial.println(row.right);
    --pending;
  } else if (monitor && now - lastPrint >= 150) {
    lastPrint = now;
    Serial.print("RAW "); showBits(raw);
    if (ready) { Serial.print(" LINE "); showBits(mask); }
    Serial.println();
  }
}
