// Exercise the same stop, recovery and calibration paths as the real sketch.
#include "../../firmware/MoseRase/MoseRase.ino"
#include <cstdio>

int drive(int i) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  return output[motorPins[i]];
#else
  return output[i];
#endif
}
bool powered() {
  bool enabled = false;
  for (int i = 0; i < 8; i += 2) {
    assert(!(drive(i) && drive(i+1)));
    if (drive(i) || drive(i+1)) enabled = true;
  }
  return enabled;
}
void tick(int raw, char c=0, unsigned dt=5, bool held=false) {
  for (int i=0; i<5; ++i) pinValue[sensors[i]] = (raw >> i) & 1;
  pinValue[button] = !held;
  if (c) Serial.q.push_back(c);
  ms += dt;
  loop();
  if (state == IDLE) assert(!powered());
}
void repeat(int raw, int count) { for (int i=0; i<count; ++i) tick(raw); }
void report(const char* test) {
  std::printf("%s,%d,%d,%d,%d,%d\n",test,ready,state == RUN,powered(),drive(0)-drive(1),drive(4)-drive(5));
}
void stopped(const char* name) {
  assert(state == IDLE && !powered());
  report(name);
}
void go(int raw=27) {
  repeat(raw,12);
  tick(raw,'g');
  assert(state==RUN && powered());
}
void sweep(int bg) {
  repeat(bg,12);
  tick(bg,'c');
  repeat(bg,100);
  assert(!ready && state == SWEEP);
  for (int i=0; i<5; ++i) repeat(bg^(1<<i),300);
  repeat(bg,100);
  assert(ready && prefs.bg==bg && background==bg);
}
int main() {
  std::puts("case,ready,running,powered,LF_IN1minusIN2,RF_IN1minusIN2");
  setup();
  repeat(4,12); tick(4,'g'); stopped("uncalibrated_go");
  for (int i=0; i<4; ++i) {
    repeat(0,12); tick(0,'1'+i);
    assert(drive(2*i+(polarity[i]<0)) == 90);
    repeat(0,69); assert(powered()); tick(0); assert(state == IDLE);
  }
  repeat(0,12); tick(0,'1'); ms+=60; guardTimer(nullptr);
  assert(!powered()); tick(0,'2'); stopped("test_guard");
  sweep(0);
  repeat(0,12); tick(0,'c'); repeat(0,100); repeat(31,3); repeat(0,1597);
  assert(!ready && prefs.bg == 255);
  stopped("simultaneous_three_samples");
  repeat(4,12); tick(4,'g'); stopped("go_after_failed_sweep");
  sweep(0); repeat(0,12); tick(0,'c'); tick(4);
  assert(!ready && prefs.bg==255);
  stopped("unstable_recalibration");
  prefs.writable=false;
  repeat(0,12); bool was = tightTurns; tick(0,'p');
  assert(tightTurns==was);
  prefs.writable=true;
  sweep(31);
  repeat(31,12); tick(27,'g'); stopped("single_center");
  go(); repeat(27,120);
  tick(27,0,51); stopped("51ms_timeout");
  go(); tick(27,'g',51); stopped("timeout_queued_go");
  go(); ms+=60; guardTimer(nullptr); assert(!powered());
  tick(27,'g'); stopped("run_guard");
  go(); Serial.q.push_back('s'); Serial.q.push_back('g');
  tick(27); tick(27,'1'); stopped("queued_s_g");
  go(); for(int i=0;i<100;i++) Serial.q.push_back('g');
  tick(27,'s'); stopped("backlog");
  go(); repeat(27,120); repeat(31,35);
  assert(state==RUN && !powered()); report("blind_175ms");
  tick(31); stopped("blind_180ms");
  repeat(27,12); tick(27,'n'); go(); repeat(31,8);
  report("narrow_40ms"); repeat(31,7); report("narrow_75ms");
  tick(27,'s'); repeat(27,12); tick(27,'n');
  for (int n=0; n<=1; ++n) {
    if (n) tick(27,'n');
    for (int hit : {27,15}) {
      go();
      for (int i=1;i<=1750;++i) {
        tick(i%35 ? 31 : hit);
        if(i>=36) assert(state==IDLE);
      }
      stopped(n ? (hit==27 ? "sparse_center_narrow" : "sparse_edge_narrow")
                : (hit==27 ? "sparse_center" : "sparse_edge"));
    }
  }
  tick(27,'n'); go(); repeat(31,34);
  tick(31,0,5,true); tick(31,0,5,true);
  for (int i=0;i<40;++i) tick(27,0,5,true);
  stopped("stop_press_across_loss");
  repeat(27,12);
  for (int i=0;i<12;++i) tick(27,0,5,true);
  assert(state==RUN && powered()); report("fresh_boot_press");
  repeat(27,12); tick(27,0,5,true); stopped("boot_stop");
  go(); repeat(27,59999); assert(state==RUN); report("constant_center_299995ms");
  tick(27); stopped("300s_limit");
  assert(recorded==traceCapacity);
  repeat(27,12); tick(27,'d'); assert(pending==traceCapacity-1);
  tick(27,'s'); assert(!pending);
  ms = lastTick = UINT32_MAX - 105;
  go(); repeat(27,25); assert(state==RUN);
  tick(27,'s'); stopped("clock_wrap");
  go(25); assert(drive(1)==0 && drive(4)==0); report("start_mask6");
  tick(27,'s');
  for (int cruise : profiles) for(int tight : {0,1}) for (int n : {0,1}) {
    int peak=0, negative=0;
    race::Controller warm;
    warm.narrow = n;
    warm.tightTurns = tight;
    for (int tick=0; tick<120; ++tick) warm.step(4,cruise);
    for (int k=0; k<32768; ++k) {
      auto test=warm;
      for (int shift : {0,5,10}) {
        auto cmd=test.step((k>>shift)&31,cruise);
        for (int duty : {cmd.left,cmd.right}) {
          assert(duty>=-cruise && duty<=cruise);
          peak=std::max(peak,duty); negative=std::min(negative,duty);
        }
      }
    }
    std::fprintf(stderr,"%d turns=%d narrow=%d range %d..%d\n",cruise,tight,n,negative,peak);
  }
}
