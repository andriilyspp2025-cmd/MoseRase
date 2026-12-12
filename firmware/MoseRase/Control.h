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
  int recovery = 0, candidate = 0, weakMs = 0, runningMs = 0;

  // A zero command is never delayed. Require a neutral tick before reversing.
  static int wheel(int wanted, int old, int limit, int rise) {
    if (wanted * old < 0) return 0;
    int allowed = (old < 0 ? -old : old) + rise;
    if (allowed > limit) allowed = limit;
    return wanted > allowed ? allowed : (wanted < -allowed ? -allowed : wanted);
  }

  Command output(int left, int right, int limit, int rise = 36) {
    last = {wheel(left, last.left, limit, rise), wheel(right, last.right, limit, rise), false};
    return last;
  }

  Command stop() {
    last = {0, 0, true};
    return last;
  }

  Command step(uint8_t mask, int cruise, int elapsed = tickMs) {
    if (last.lost || elapsed <= 0 || elapsed > 50 || cruise < corner || cruise > 255) return stop();
    int offset = position[mask & 31];
    const bool valid = offset != unknown;
    // Integrate poor signal quality. A good sample repays at most 3 nominal ticks.
    weakMs += valid ? -3 * tickMs : elapsed;
    if (weakMs < 0) weakMs = 0;
    if (weakMs >= lossMs) return stop();
    runningMs += elapsed;
    if (!valid) recovery = 0;
    else if (missing >= 15) {
      if (offset - candidate > 2 || candidate - offset > 2) recovery = 0;
      candidate = offset;
      ++recovery;
    }
    if (!valid || (missing >= 15 && recovery < 3)) {
      missing += elapsed;
      straightMs = 0;
      if (missing >= lossMs) return stop();
      if (missing <= 10) return last;
      derivative = 0;
      speed = speed < 65 ? speed : 65;
      // At crawl speed the 16 mm stripe can sit between adjacent sensors.
      // Keep turning briefly without forward drive, only with a known side.
      if (narrow && cruise == 108 && !mask && direction && missing <= 90)
        return output(direction * 86, -direction * 86, cruise);
      if (missing <= 35) return output(speed, speed, cruise);
      if (valid || mask) return output(0, 0, cruise);
      if (narrow) {
        int side = direction ? direction : 1;
        if (missing > 70) side = -side;
        return output(65 + side * 70, 65 - side * 70, cruise, 12);
      }
      if (!direction) return output(0, 0, cruise);
      return output(direction * 63, -direction * 63, cruise, 16);
    }

    float error = offset * 0.5f;
    if (missing || runningMs == elapsed) previous = error;
    missing = recovery = 0;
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
    float gain = tightTurns ? ((narrow && cruise == 108) ? 90.0f : 75.0f) : kp;
    int turn = int(roundf(gain * error + kd * derivative));

    int target = cruise - int((cruise - corner) * fabsf(error) / 2);
    if (tightTurns && offset && target > 105) target = 105;
    int ramp = straightMs >= 15 && cruise > 108 ? 4 : 2;
    speed += ramp;
    if (speed > target) speed = target;
    // Reduce common thrust before clipping steering. Avoid a reverse kick at launch.
    int steerLimit = (cruise + 68) / 2;
    if (runningMs <= 100 && steerLimit > speed) steerLimit = speed;
    if (turn > steerLimit) turn = steerLimit;
    if (turn < -steerLimit) turn = -steerLimit;
    int headroom = cruise - (turn < 0 ? -turn : turn);
    int base = speed < headroom ? speed : headroom;
    return output(base + turn, base - turn, cruise);
  }
};
}
