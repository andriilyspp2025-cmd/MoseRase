#include "../../firmware/MoseRase/Control.h"

static race::Controller controller;

extern "C" void resetController(int narrow, int tightTurns) {
  controller = race::Controller{};
  controller.narrow = narrow;
  controller.tightTurns = tightTurns;
}

extern "C" int stepController(int mask, int cruise, int *left, int *right) {
  auto command = controller.step(mask, cruise);
  *left = command.left;
  *right = command.right;
  return command.lost;
}
