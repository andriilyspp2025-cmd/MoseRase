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
        assert(left.left >= -cruise && left.left <= cruise);
        assert(left.right >= -cruise && left.right <= cruise);
      }
      assert(a.last.lost == (race::position[mask] == race::unknown));
    }
    for (int narrow : {0,1}) for (int turns : {0,1}) {
      Controller c;
      c.narrow = narrow;
      c.tightTurns = turns;
      for (int tick=0; tick<110; ++tick) c.step(4,cruise);
      for (int mask : {0,20,17,31,15}) {
        auto gap = c.step(mask,cruise);
        assert(gap.left == cruise && gap.right == cruise);
        assert(!c.step(4,cruise).lost);
      }
      Controller gap = c;
      for (int tick=0; tick<8; ++tick) assert(!gap.step(0,cruise).lost);
      for (int tick=0; tick<2; ++tick) {
        assert(!gap.step(4,cruise).lost);
        assert(gap.missing > 0);
      }
      assert(!gap.step(4,cruise).lost && gap.missing == 0);
      for (int hit : {1,4,16}) {
        Controller sparse=c;
        for (int i=0;i<35;++i) assert(!sparse.step(i==34 ? hit : 0,cruise).lost);
        auto stop=sparse.step(0,cruise);
        assert(stop.lost && !stop.left && !stop.right);
        assert(sparse.step(4,cruise).lost);
      }
      for(int i=0;i<30;++i) c.step(16,cruise);
      assert(c.last.left > c.last.right);
      int exitMs=0;
      do {
        auto previous=c.last;
        auto cmd=c.step(4,cruise);
        assert(previous.left * cmd.left >= 0 && previous.right * cmd.right >= 0);
        exitMs+=race::tickMs;
        assert(exitMs<=200);
      } while (c.last.left!=cruise || c.last.right!=cruise);
      if (!narrow && !turns) printf("PWM %d, return to cruise %d ms\n",cruise,exitMs);
      assert(c.step(4,cruise,51).lost);
    }
  }
}
