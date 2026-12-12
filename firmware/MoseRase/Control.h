#pragma once
#include <stdint.h>
#include <math.h>

namespace race {
constexpr int tickMs = 5;
constexpr int lossMs = 180;
constexpr int corner = 72;
constexpr float kp = 52;
constexpr float kd = 0.55f;

struct Command {
  int left, right;
  bool lost;
};

// Sensor 0 is on the left. Only one contiguous line is valid at start.
inline bool centered(uint8_t mask) {
  return mask == 4 || mask == 6 || mask == 12 || mask == 14;
}

struct Controller {
  float previous = 0, derivative = 0;
  int speed = 0, direction = 0, missing = 0;

  Command step(uint8_t mask, int cruise) {
    if (!mask || mask == 31) {
      missing += tickMs;
      derivative = 0;
      speed = 0;
      if (missing >= lossMs) return {0, 0, true};
      // Cross brief gaps and intersections, then coast if direction is unknown.
      if (missing <= 35) return {65, 65, false};
      if (mask == 31 || !direction) return {0, 0, false};
      return {direction * 63, -direction * 63, false};
    }
    int sum = 0, count = 0;
    for (int i = 0; i < 5; ++i) {
      if (mask & (1 << i)) {
        sum += i - 2;
        ++count;
      }
    }
    float error = float(sum) / count;
    if (missing) previous = error;
    missing = 0;
    if (error != 0) direction = error > 0 ? 1 : -1;
    derivative += 0.22f * ((error - previous) * 1000 / tickMs - derivative);
    previous = error;
    int turn = int(roundf(kp * error + kd * derivative));
    if (turn > 140) turn = 140;
    if (turn < -140) turn = -140;
    int target = cruise - int((cruise - corner) * fabsf(error) / 2);
    if (speed < target) speed += 2;
    if (speed > target) speed = target;
    return {speed + turn, speed - turn, false};
  }
};
}
