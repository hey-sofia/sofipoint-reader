#include "FactText.h"

#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"

void factText::duration(char* const out, const size_t size, const uint32_t seconds) {
  const int minutes = static_cast<int>(seconds / 60);
  if (minutes < 60) {
    snprintf(out, size, tr(STR_DURATION_MINUTES), minutes);
  } else {
    snprintf(out, size, tr(STR_DURATION_HOURS_MINUTES), minutes / 60, minutes % 60);
  }
}

void factText::hour(char* const out, const size_t size, const int hour) {
  if (SETTINGS.clockFormat == 1) {
    snprintf(out, size, "%d %s", (hour + 11) % 12 + 1, hour < 12 ? "AM" : "PM");
  } else {
    snprintf(out, size, "%02d:00", hour);
  }
}

void factText::time(char* const out, const size_t size, const int hour, const int minute) {
  if (SETTINGS.clockFormat == 1) {
    snprintf(out, size, "%d:%02d %s", (hour + 11) % 12 + 1, minute, hour < 12 ? "AM" : "PM");
  } else {
    snprintf(out, size, "%02d:%02d", hour, minute);
  }
}

void factText::nthWord(char* const out, const size_t size, const char* words, int n) {
  while (n > 0 && *words) {
    if (*words++ == ' ') --n;
  }
  const size_t length = std::min(strcspn(words, " "), size - 1);
  memcpy(out, words, length);
  out[length] = '\0';
}
