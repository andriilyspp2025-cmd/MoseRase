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

// Position in half-sensor steps, indexed by the five-bit BFD mask.
// Reject separated hits and broad markings instead of steering to their mean.
constexpr int8_t unknown = 9;
constexpr int8_t position[32] = {
  unknown, -4, -2, -3, 0, unknown, -1, -2,
  2, unknown, unknown, unknown, 1, unknown, 0, unknown,
  4, unknown, unknown, unknown, unknown, unknown, unknown, unknown,
  3, unknown, unknown, unknown, 2, unknown, unknown, unknown
};

struct Controller {
  bool narrow = false;
  bool tightTurns = false;
  float previous = 0, derivative = 0;
  int speed = 0, direction = 0, missing = 0, straightMs = 0;
  Command last = {0, 0, false};

  Command step(uint8_t mask, int cruise, int elapsed = tickMs) {
    int offset = position[mask & 31];
    if (offset == unknown) {
      missing += elapsed;
      straightMs = 0;
      if (missing >= lossMs) return {0, 0, true};
      if (missing <= 10) return last;
      derivative = 0;
      speed = speed < 65 ? speed : 65;
      if (missing <= 35) return {speed, speed, false};
      if (narrow && !mask) {
        // A narrow stripe may pass between sensors. Probe both sides.
        int side = direction ? direction : 1;
        if (missing > 70) side = -side;
        return {75 + side * 110, 75 - side * 110, false};
      }
      if (mask || !direction) return {0, 0, false};
      return {direction * 63, -direction * 63, false};
    }

    float error = offset * 0.5f;
    if (missing) previous = error;
    missing = 0;
    if (offset) {
      direction = offset > 0 ? 1 : -1;
      straightMs = 0;
    } else {
      straightMs += elapsed;
      if (straightMs >= 100) direction = 0;
    }

    float slope = (error - previous) * 1000 / elapsed;
    derivative += (elapsed / (18.0f + elapsed)) * (slope - derivative);
    previous = error;
    float gain = tightTurns ? 72.0f : kp;
    int turn = int(roundf(gain * error + kd * derivative));
    if (turn > 140) turn = 140;
    if (turn < -140) turn = -140;

    int target = cruise - int((cruise - corner) * fabsf(error) / 2);
    if (tightTurns && offset && target > 105) target = 105;
    // Keep differential steering authority when the outer wheel reaches full PWM.
    int headroom = 255 - int(fabsf(turn));
    if (target > headroom) target = headroom;
    int ramp = straightMs >= 15 && cruise > 108 ? 4 : 2;
    speed += ramp;
    if (speed > target) speed = target;
    last = {speed + turn, speed - turn, false};
    return last;
  }
};
}
