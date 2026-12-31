#pragma once
#include <stdint.h>

namespace gauge {
enum Page { RPM, SPEED, COOLANT, INTAKE, QUAD, BOOST, CODES, SETTINGS, UNITS, PAGES };
constexpr unsigned manifold = 4, barometer = 5, channels = 6;
enum Mode : uint8_t { Demo, Vehicle, Picker };
constexpr Mode chooseMode(bool demo, bool saved) {
  return demo ? Demo : (saved ? Vehicle : Picker);
}
constexpr int missing = -999;
constexpr uint8_t pid[] = {12, 13, 5, 15, 11, 51};
constexpr const char *request[] = {"010C", "010D", "0105", "010F", "010B", "0133"};
constexpr const char *init[] = {"ATD", "ATE0", "ATL0", "ATH0", "ATSP0"};

struct Sample {
  int value = missing;
  uint32_t when = 0;
  constexpr int read(uint32_t now) const {
    return now - when < 5000 ? value : missing;
  }
};

constexpr int hex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

struct Reply {
  char data[768] = {};
  unsigned size = 0;
  bool done = false;
  bool lost = false;

  constexpr void push(char c) {
    if (done) return;
    if (c == '>') done = true;
    else if (!c || size == sizeof(data)-1) lost = true;
    else data[size++] = c;
  }

  constexpr bool ok(const char *command) const {
    if (!done || lost) return false;
    bool echo = false, ack = false;
    for (unsigned i = 0; i < size;) {
      unsigned start = i;
      while (i < size && data[i] != '\r' && data[i] != '\n') ++i;
      unsigned end = i++;
      while (start < end && data[start] == ' ') ++start;
      while (end > start && data[end-1] == ' ') --end;
      if (start == end) continue;
      if (ack) return false;
      if (end-start == 2 && data[start] == 'O' && data[start+1] == 'K') ack = true;
      else {
        if (echo) return false;
        for (; start < end; ++start)
          if (!*command || data[start] != *command++) return false;
        if (*command) return false;
        echo = true;
      }
    }
    return ack;
  }

  // Decode only complete headerless lines for the outstanding Mode 01 request.
  constexpr int decode(unsigned channel) const {
    if (!done || lost || channel >= channels) return missing;
    uint32_t word = 0;
    unsigned digits = 0;
    for (unsigned i = 0; i <= size; ++i) {
      char c = data[i];
      if (i == size || c == '\r' || c == '\n') {
        unsigned bits = channel == RPM ? 16 : 8;
        if (digits == 4 + bits/4 && (word >> bits) == 0x4100u + pid[channel]) {
          if (channel == RPM) return ((word & 65535) + 2) / 4;
          return int(word & 255) - (channel == COOLANT || channel == INTAKE ? 40 : 0);
        }
        digits = word = 0;
      } else if (c != ' ' && c != '\t') {
        int n = hex(c);
        if (n < 0 || digits >= 8) digits = 9;
        else { word = (word << 4) | n; ++digits; }
      }
    }
    return missing;
  }
};

struct Target {
  char name[64] = {};
  char service[37] = "FFF0", write[37] = "FFF2", notify[37] = "FFF1";

  constexpr bool uuid(const char *&s, char *out) {
    unsigned n = 0;
    while (*s && *s != '|') {
      if (n == 36) return false;
      bool dash = n == 8 || n == 13 || n == 18 || n == 23;
      if (dash ? *s != '-' : hex(*s) < 0) return false;
      out[n++] = *s++;
    }
    out[n] = 0;
    return n == 4 || n == 8 || n == 36;
  }
  // Parse into a fresh Target. Preserve spaces and case in the advertised name.
  constexpr bool parse(const char *s) {
    unsigned n = 0;
    bool visible = false;
    while (*s && *s != '|') {
      if (n == sizeof(name)-1) return false;
      if (*s != ' ') visible = true;
      name[n++] = *s++;
    }
    name[n] = 0;
    if (!visible) return false;
    return !*s || (++s, uuid(s,service) && *s++ == '|' &&
                      uuid(s,write) && *s++ == '|' && uuid(s,notify) && !*s);
  }
};

struct Swipe {
  int x = 0, y = 0;
  bool active = false, fired = false;
  constexpr int move(int px, int py) {
    if (!active) { active = true; fired = false; x = px; y = py; }
    int dx = px-x, dy = py-y;
    if (fired || dx*dx < 40*40 || dx*dx < 2*dy*dy) return 0;
    fired = true;
    return dx < 0 ? 1 : -1;
  }
};
} // namespace gauge
