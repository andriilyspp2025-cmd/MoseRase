#pragma once
#include <cassert>
constexpr int ESP_OK = 0;
using esp_timer_handle_t = void (*)(void*);
struct esp_timer_create_args_t { esp_timer_handle_t callback; const char *name; };
inline int esp_timer_create(esp_timer_create_args_t* spec, esp_timer_handle_t* out) {
  *out = spec->callback;
  return ESP_OK;
}
inline int esp_timer_start_periodic(esp_timer_handle_t timer, int us) {
  assert(us == 10000 && timer);
  return ESP_OK;
}
