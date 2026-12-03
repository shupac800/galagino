#pragma once
#include <stdint.h>
namespace galagino_touch {
constexpr uint32_t minimumMoveMs = 42;
constexpr uint32_t releaseDebounceMs = 9;
// The Galaga 51xx samples once per emulated frame and needs a low
// sample to re-arm. 30 ms spans one read without joining 50 ms taps.
constexpr uint32_t galagaFireMs = 30;
constexpr int initialSide(int x) { return x < 160 ? -1 : 1; }
constexpr int dragSide(int origin, int x) {
  return x < origin-6 ? -1 : x > origin+6 ? 1 : initialSide(origin);
}
constexpr bool pulseActive(uint32_t now, uint32_t press) {
  return uint32_t(now-press) < minimumMoveMs;
}
}
