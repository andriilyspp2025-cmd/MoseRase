#pragma once
struct Preferences {
  int bg = -1;
  bool turns = false;
  bool writable = true;
  bool begin(const char*, bool) { return true; }
  int getUChar(const char*, int fallback) { return bg == -1 ? fallback : bg; }
  bool getBool(const char*, bool) { return turns; }
  int putBool(const char*, bool v) { if (writable) turns = v; return writable; }
  int putUChar(const char*, int v) { if (writable) bg = v; return writable; }
};
