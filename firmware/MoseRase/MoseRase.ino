#include <Arduino.h>
#include <Preferences.h>
#include <esp_arduino_version.h>
#include "Control.h"

// Left front, left rear, right front, right rear. Swap a sign after bench testing.
constexpr uint8_t motorPins[] = {16, 17, 18, 19, 21, 22, 23, 25};
constexpr int polarity[] = {1, 1, -1, -1};
constexpr int trimPercent[] = {100, 100, 100, 100};
constexpr uint8_t sensors[] = {32, 33, 34, 35, 39};
constexpr int button = 13;
// Normally closed bumper between GPIO27 and GND. Enable only after installation.
constexpr bool useBumper = false;
constexpr int bumperPin = 27;
constexpr int frequency = 20000;
constexpr int profiles[] = {108, 153, 202};

enum State { IDLE, BACKGROUND, SWEEP, TEST, RUN };
State state = IDLE;
Preferences prefs;
race::Controller control;
uint32_t started, lastTick, lastPrint, changed;
uint8_t background, candidate, seen, previousMask, stableBits;
bool ready, monitor, pressed, lastRaw, buttonReleased;
int profile = 0;
bool narrowLine = false;

void pwm(int i, int value) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(motorPins[i], value);
#else
  ledcWrite(i, value);
#endif
}

void motor(int i, int duty) {
  int value = duty * polarity[i] * trimPercent[i] / 100;
  int active = 2 * i + (value < 0);
  pwm(active ^ 1, 0);
  pwm(active, min(255, abs(value)));
}

void stopAll() {
  for (int i = 0; i < 4; ++i) motor(i, 0);
  state = IDLE;
}

uint8_t readSensors() {
  uint8_t raw = 0;
  for (int i = 0; i < 5; ++i) raw |= digitalRead(sensors[i]) << i;
  return raw;
}

void showBits(uint8_t bits) {
  for (int i = 0; i < 5; ++i) Serial.print((bits >> i) & 1);
}

bool bumperOpen() {
  return useBumper && digitalRead(bumperPin) == HIGH;
}

void startRun(uint8_t mask, uint32_t now) {
  if (bumperOpen()) return;
  if (!ready || !race::centered(mask)) {
    Serial.println("Calibrate and center BFD first");
    return;
  }
  control = race::Controller{};
  control.narrow = narrowLine;
  state = RUN;
  started = now;
  Serial.println("RUN");
}

void handleCommand(char c, uint8_t raw, uint32_t now) {
  if (c == 's' || c == ' ') {
    stopAll();
    Serial.println("STOP");
    return;
  }
  if (state != IDLE || pressed) return;
  if (c == 'g') startRun(raw ^ background, now);
  if (c == 'n') {
    narrowLine = !narrowLine;
    Serial.println(narrowLine ? "Narrow ON" : "Narrow OFF");
  }
  if (c == 'm') monitor = !monitor;
  if (c == 'c') {
    state = BACKGROUND;
    started = now;
    candidate = raw;
    Serial.println("Hold still on background");
  }
  if (c >= '1' && c <= '4' && !bumperOpen()) {
    state = TEST;
    started = now;
    motor(c - '1', 90);
  }
  if (c >= 'a' && c <= 'b') profile = c - 'a';
  if (c == 'f') profile = 2;
  if (c == 'a' || c == 'b' || c == 'f') Serial.println(profiles[profile]);
}

void setup() {
  Serial.begin(115200);
  pinMode(button, INPUT_PULLUP);
  if (useBumper) pinMode(bumperPin, INPUT_PULLUP);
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
  prefs.begin("moserase", false);
  background = prefs.getUChar("bg", 255);
  ready = background <= 31;
  Serial.println(ready ? "Ready" : "Calibrate with c");
  Serial.println("m monitor | n narrow | c calibrate | 1-4 wheels | a/b/f speed | g go | s stop");
}

void loop() {
  uint32_t now = millis();
  uint32_t elapsed = now - lastTick;
  if (elapsed < race::tickMs) { delay(1); return; }
  if ((state == RUN || state == TEST) && bumperOpen()) {
    stopAll();
    Serial.println("Bumper open");
    buttonReleased = false;
    lastTick = now;
    return;
  }
  if (state == RUN && elapsed > 50) {
    stopAll();
    Serial.println("Control timeout");
  }
  lastTick = now;
  uint8_t raw = readSensors();
  bool down = digitalRead(button) == LOW;
  if (down != lastRaw) { lastRaw = down; changed = now; }
  if (now - changed >= 25) {
    if (!down) buttonReleased = true;
    if (down && !pressed && buttonReleased) {
      if (state == IDLE) startRun(raw ^ background, now);
      else stopAll();
    }
    pressed = down;
  }
  if (Serial.available()) handleCommand(Serial.read(), raw, now);

  if (state == BACKGROUND) {
    if (raw != candidate) {
      stopAll();
      Serial.println("Unstable background. Retry c");
    } else if (now - started >= 500) {
      state = SWEEP;
      started = now;
      seen = previousMask = stableBits = 0;
      Serial.println("Sweep line across all sensors for 8 seconds");
    }
  } else if (state == SWEEP) {
    uint8_t bits = raw ^ candidate;
    seen |= bits & previousMask & stableBits;
    stableBits = previousMask;
    previousMask = bits;
    if (now - started >= 8000) {
      stopAll();
      if (seen == 31 && prefs.putUChar("bg", candidate) == 1) {
        ready = true;
        background = candidate;
        Serial.println("Saved");
      } else {
        Serial.print("Calibration failed. Seen ");
        showBits(seen);
        Serial.println();
      }
    }
  } else if (state == TEST && now - started >= 350) {
    stopAll();
  } else if (state == RUN) {
    race::Command cmd = control.step(raw ^ background, profiles[profile],
                                     now == started ? race::tickMs : elapsed);
    if (cmd.lost || now - started >= 300000UL) {
      stopAll();
      Serial.println(cmd.lost ? "Line lost" : "Time limit");
    } else {
      motor(0, cmd.left);
      motor(1, cmd.left);
      motor(2, cmd.right);
      motor(3, cmd.right);
    }
  }
  if (monitor && state == IDLE && now - lastPrint >= 150) {
    lastPrint = now;
    Serial.print("RAW ");
    showBits(raw);
    if (ready) { Serial.print(" LINE "); showBits(raw ^ background); }
    Serial.println();
  }
}
