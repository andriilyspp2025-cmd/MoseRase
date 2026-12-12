#pragma once
// Simplified Arduino interfaces for running the real setup() and loop() in a host process.
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <deque>

using std::min;
constexpr int INPUT = 1, INPUT_PULLUP = 2, LOW = 0;
uint32_t ms = 0;
int pinValue[40] = {}, output[40] = {};
inline void delay(unsigned t) { ms += t; }
inline uint32_t millis() { return ms; }
inline int digitalRead(int n) { return pinValue[n]; }
inline void pinMode(int, int) {}
struct Port {
  std::deque<char> q;
  void begin(unsigned) {}
  int available() { return q.size(); }
  char read() { char c = q.front(); q.pop_front(); return c; }
  template <typename T> void print(T) {}
  template <typename T> void println(T) {}
  void println() {}
} Serial;
inline bool ledcSetup(int, int, int) { return true; }
inline bool ledcAttach(int, int, int) { return true; }
inline void ledcAttachPin(int, int) {}
inline void ledcWrite(int i, int duty) {
  assert(i >= 0 && i < 40 && duty >= 0 && duty <= 255);
  output[i] = duty;
}
