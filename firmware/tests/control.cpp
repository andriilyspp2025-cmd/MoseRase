#include "../MoseRase/Control.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using race::Controller;

int main() {
  for (int cruise : {108, 153, 202}) {
    for (int mask = 0; mask < 32; ++mask) {
      int reflected = 0;
      for (int bit = 0; bit < 5; ++bit)
        reflected |= ((mask >> bit) & 1) << (4 - bit);
      Controller a, b;
      for (int tick = 0; tick < 110; ++tick) {
        auto left = a.step(mask, cruise);
        auto right = b.step(reflected, cruise);
        assert(left.left == right.right && left.right == right.left);
        assert(left.left >= -255 && left.left <= 255);
        assert(left.right >= -255 && left.right <= 255);
      }
      assert(a.missing > 0 || race::position[mask] != race::unknown);
    }
    Controller turns;
    turns.tightTurns = true;
    for (int tick = 0; tick < 110; ++tick) turns.step(4, cruise);
    assert(turns.speed == cruise);
    auto correction = turns.step(8, cruise);
    assert(correction.left > correction.right && turns.speed <= 105);
    assert(correction.left <= 255 && correction.right >= -255);
    for (int tick = 0; tick < 36; ++tick) turns.step(0, cruise);
    assert(turns.step(0, cruise).lost);
    Controller probe;
    probe.narrow = true;
    probe.step(4, cruise);
    assert(probe.step(0, cruise, 35).left == 2);
    auto first = probe.step(0, cruise, 35);
    auto second = probe.step(0, cruise, 5);
    assert(first.left == second.right && first.right == second.left);
    assert(probe.step(31, cruise).left == 0);
    for (int i = 0; i < 19; ++i) assert(!probe.step(0, cruise).lost);
    assert(probe.step(0, cruise).lost);
    Controller c;
    for (int tick = 0; tick < 110; ++tick) c.step(4, cruise);
    for (int mask : {0, 20, 17, 31, 15}) {
      auto gap = c.step(mask, cruise);
      assert(gap.left == cruise && gap.right == cruise);
      auto back = c.step(4, cruise);
      assert(back.left == cruise && back.right == cruise);
    }
    for (int tick = 0; tick < 30; ++tick) c.step(16, cruise);
    int exitMs = 0;
    do {
      auto cmd = c.step(4, cruise);
      exitMs += race::tickMs;
      assert(exitMs <= 325);
      if (cmd.left == cruise && cmd.right == cruise) break;
    } while (true);
    printf("PWM %d, return to cruise %d ms\n", cruise, exitMs);
    if (cruise == 202) assert(exitMs <= 175);
    for (int tick = 0; tick < 25; ++tick) c.step(4, cruise);
    auto gap = c.step(0, cruise, 40);
    assert(gap.left == 0 && gap.right == 0);
    auto turn = c.step(16, cruise);
    assert(turn.left > turn.right);
    auto seek = c.step(0, cruise, 40);
    assert(seek.left > 0 && seek.right < 0);
    for (int i = 0; i < 4; ++i) assert(!c.step(0, cruise, 34).lost);
    auto stop = c.step(0, cruise, 5);
    assert(stop.lost && !stop.left && !stop.right);
  }
}
