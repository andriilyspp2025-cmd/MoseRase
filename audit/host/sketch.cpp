// Diagnostic sequences reproduce observations on c436372, including unsafe behavior.
// Output is a record, not a specification for future firmware.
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
int main() {
  std::puts("case,ready,running,powered,LF_IN1minusIN2,RF_IN1minusIN2");
  setup();
  tick(4,'g'); assert(state == IDLE);
  report("uncalibrated_go");
  for (int i=0; i<4; ++i) {
    tick(0,'1'+i);
    assert(drive(2*i+(polarity[i]<0)) == 90);
    repeat(0,69); assert(powered()); tick(0); assert(state == IDLE);
  }
  // Three simultaneous samples of all five channels, no spatial sweep.
  tick(0,'c'); repeat(0,100); repeat(31,3); repeat(0,1597);
  report("simultaneous_three_samples");
  tick(0,'c'); repeat(0,1700);
  tick(4,'g'); report("go_after_failed_sweep"); tick(4,'s');
  prefs.writable=false;
  tick(0,'p');
  assert(tightTurns && !prefs.turns);
  tick(0,'p');
  prefs.writable=true;
  // Normal calibration on an inverted sensor bank.
  tick(31,'c'); repeat(31,100);
  for (int i=0; i<5; ++i) repeat(31^(1<<i),320);
  assert(ready && background==31);
  tick(27,'g'); repeat(27,120);
  tick(27,0,51); report("51ms_timeout"); assert(state==IDLE);
  tick(27,'g'); repeat(27,120);
  tick(27,'g',51); report("51ms_timeout_and_queued_go");
  tick(27,'s');
  Serial.q.push_back('s'); Serial.q.push_back('g');
  tick(27); assert(state == IDLE); tick(27); report("queued_s_g"); tick(27,'s');
  tick(27,'g'); repeat(27,120);
  for (int i=0; i<6; ++i) tick(27,0,5,true);
  assert(state==IDLE); repeat(27,8);
  tick(27,'g'); repeat(27,120); repeat(31,35);
  report("blind_175ms"); tick(31); assert(state==IDLE); report("blind_180ms");
  tick(27,'n'); tick(27,'g'); repeat(31,8); report("narrow_40ms");
  repeat(31,7); report("narrow_75ms"); tick(27,'s'); tick(27,'n');
  for (int narrow=0; narrow<=1; ++narrow) {
    if (narrow) tick(27,'n');
    tick(27,'g');
    int live=0;
    for (int i=1; i<=1750; ++i) {
      tick(i%35 ? 31 : 27); live += powered();
    }
    std::fprintf(stderr,"narrow=%d sparse center: %d/1750 powered ticks\n",narrow,live);
    report(narrow ? "sparse_center_narrow" : "sparse_center");
    tick(27,'s');
  }
  tick(27,'n');
  tick(27,'g');
  for (int i=1; i<=1750; ++i) tick(i%35 ? 31 : 15);
  report("sparse_edge"); tick(27,'s');
  // Button pressed while the firmware is still running. Loss completes first.
  tick(27,'g'); repeat(31,34);
  tick(31,0,5,true); tick(31,0,5,true);
  assert(state==IDLE);
  for (int i=0; i<4; ++i) tick(27,0,5,true);
  report("stop_press_across_loss");
  tick(27,'s'); repeat(27,8);
  tick(27,'g'); repeat(27,59999); report("constant_center_299995ms");
  tick(27); assert(state == IDLE); report("300s_limit");
  // Start close to unsigned millisecond wrap and cross it in a normal run.
  ms = lastTick = UINT32_MAX - 55;
  tick(27,'g'); repeat(27,25); assert(state==RUN);
  tick(27,'s'); assert(state==IDLE);
  tick(25,'g'); report("start_mask6"); tick(27,'s');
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
          assert(duty>=-255 && duty<=255);
          peak=std::max(peak,duty); negative=std::min(negative,duty);
        }
      }
    }
    std::fprintf(stderr,"%d turns=%d narrow=%d range %d..%d\n",cruise,tight,n,negative,peak);
  }
}
