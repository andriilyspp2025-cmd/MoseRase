// Closed-loop planar simulation. Distances in metres, angles in radians.
#include "Control.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

struct Course {
  const char* name;
  double amplitude, period;
  // Smooth alternating bends with a straight approach and exit.
  double distance(double x, double y) const {
    double phase = std::clamp((x - .5) / period, 0., 2.) * 2 * M_PI;
    double slope = amplitude * 2 * M_PI / period * sin(phase);
    return (y - amplitude * (1 - cos(phase))) / hypot(1., slope);
  }
};

void run(Course track, int seed, int width, int cruise, bool narrow, int mirror) {
  std::mt19937 rng(seed);
  auto unit = [&]() { return double(rng()) / rng.max(); };
  double lag = .035 + .075 * unit();
  double grip = .55 + .35 * unit();
  double load = .68 + .24 * unit();
  double scale[4], wheel[4] = {};
  for (double& motor : scale) motor = load * (0.94 + .12 * unit());
  double x = 0, y = .006 * (unit() - .5), heading = 0;
  double peak = 0, squared = 0;
  int blanks = 0;
  race::Controller controller;
  controller.narrow = narrow;
  track.amplitude *= mirror;
  constexpr double dt = race::tickMs / 1000.;
  constexpr double maxSpeed = M_PI * .060 * 500 / 60;
  constexpr double sensorY[] = {-.054, -.028, 0, .028, .054};
  const char* outcome = "timeout";
  int ticks = 0;
  while (ticks < 4000) {
    ++ticks;
    double c = cos(heading), s = sin(heading);
    int mask = 0;
    for (int i = 0; i < 5; ++i) {
      double forward = i == 2 ? .123 : .109;
      double distance = track.distance(x + c*forward - s*sensorY[i],
                                       y + s*forward + c*sensorY[i]);
      if (fabs(distance) <= .0005 * width + .002) mask |= 1 << i;
    }
    if (unit() < .006) mask = 0;
    if (!mask) ++blanks;
    auto cmd = controller.step(mask, cruise);
    if (cmd.lost) { outcome = "lost"; break; }
    for (int i = 0; i < 4; ++i) {
      int pwm = i < 2 ? cmd.left : cmd.right;
      double duty = copysign(std::max(0, abs(pwm) - 30) / 225., pwm);
      wheel[i] += (maxSpeed * scale[i] * duty - wheel[i]) * dt / lag;
    }
    double left = (wheel[0] + wheel[1]) / 2;
    double right = (wheel[2] + wheel[3]) / 2;
    x += dt * c * (left + right) / 2;
    y += dt * s * (left + right) / 2;
    heading += dt * grip * (left - right) / .1248;
    double error = track.distance(x, y);
    peak = std::max(peak, fabs(error));
    squared += error * error;
    if (peak > .080) { outcome = "off"; break; }
    if (x >= 1 + 2 * track.period) { outcome = "finish"; break; }
  }
  printf("%s,%d,%d,%d,%d,%d,%s,%.3f,%.2f,%.2f,%d\n",track.name,seed,width,cruise,mirror,narrow,
         outcome,ticks*dt,1000*sqrt(squared/ticks),1000*peak,blanks);
}

int main() {
  const Course tracks[] = {{"wide",.09,1.45},{"slalom",.08,1.05},{"tight",.065,.80},
                           {"sharp",.08,.65}};
  puts("track,seed,width_mm,pwm,mirror,narrow,result,seconds,rms_mm,peak_mm,blank_ticks");
  for (auto track : tracks)
    for (int width : {16,20,25,30})
      for (int pwm : {108,153,202})
        for (int seed = 1; seed <= 20; ++seed)
          for (int mirror : {-1,1})
            for (bool narrow : {false,true}) run(track,seed,width,pwm,narrow,mirror);
}
