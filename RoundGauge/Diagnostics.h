#pragma once
#include "Gauge.h"

namespace gauge {
constexpr int pressure(Sample map, Sample baro, uint32_t now) {
  int a = map.read(now), b = baro.read(now);
  if (a <= 0 || a >= 255 || b <= 0 || b >= 255) return missing;
  if (now-map.when >= 2000 || now-baro.when >= 2000) return missing;
  return a-b;
}

// Compact one headerless ELM line at a time. Reject truncation and stray text.
struct Lines {
  const Reply &r;
  unsigned pos = 0, n = 0;
  char line[136] = {};
  constexpr bool next() {
    n = 0;
    while (pos < r.size) {
      char c = r.data[pos++];
      if (c == '\r' || c == '\n') {
        if (n) break;
      } else if (c != ' ' && c != '\t') {
        if (n == sizeof(line)-1) { line[0] = '!'; break; }
        line[n++] = c;
      }
    }
    line[n] = 0;
    return n != 0;
  }
  constexpr bool equals(const char *s) const {
    unsigned i = 0;
    while (i < n && *s && line[i] == *s) { ++i; ++s; }
    return i == n && !*s;
  }
};

enum Protocol { Unknown, Legacy, Can };
constexpr Protocol protocol(const Reply &r) {
  Lines l{r};
  if (!r.done || r.lost || !l.next()) return Unknown;
  if (l.n != 1 && !(l.n == 2 && l.line[0] == 'A')) return Unknown;
  int p = hex(l.line[l.n-1]);
  if (l.next() || p < 1 || p > 9) return Unknown;
  return p >= 6 ? Can : Legacy;
}

constexpr bool allLines(const Reply &r, const char *expected) {
  Lines l{r};
  if (!r.done || r.lost || !l.next()) return false;
  do { if (!l.equals(expected)) return false; } while (l.next());
  return true;
}

struct Codes {
  uint16_t items[32] = {};
  unsigned count = 0;
  bool valid = false;
  constexpr bool append(const uint8_t *b, unsigned len, Protocol format) {
    if (!len || b[0] != 0x43) return false;
    unsigned start = 1;
    if (format == Can) {
      if (len < 2 || len != 2u+2u*b[1]) return false;
      start = 2;
    } else if (format != Legacy || len != 7) return false;
    bool padding = false;
    for (unsigned i = start; i < len; i+=2) {
      uint16_t word = b[i]*256u+b[i+1];
      if (!word) {
        if (format == Can) return false;
        padding = true;
        continue;
      }
      if (padding) return false;
      unsigned j = 0;
      while (j < count && items[j] != word) ++j;
      if (j == count) {
        if (count == 32) return false;
        items[count++] = word;
      }
    }
    return true;
  }
};

constexpr Codes stored(const Reply &r, Protocol format) {
  Codes result;
  Lines l{r};
  if (!r.done || r.lost || format == Unknown) return {};
  uint8_t payload[66] = {};
  unsigned expected = 0, used = 0, sequence = 0;
  while (l.next()) {
    if (!expected && l.n == 3 && format == Can) {
      for (int i = 0; i < 3; ++i) {
        int d = hex(l.line[i]);
        if (d < 0) return {};
        expected = 16*expected + d;
      }
      if (expected < 8 || expected > sizeof payload) return {};
      sequence = 0;
      continue;
    }
    unsigned offset = 0;
    if (expected) {
      if (l.n < 4 || l.line[1] != ':' || hex(l.line[0]) != int(sequence)) return {};
      unsigned chunk = sequence++ ? 7 : 6;
      if (chunk > expected-used) chunk = expected-used;
      if (l.n != 2+2*chunk) return {};
      offset = 2;
    }
    if (l.n % 2) return {};
    for (; offset < l.n; offset+=2) {
      int a = hex(l.line[offset]), b = hex(l.line[offset+1]);
      if (a < 0 || b < 0 || used == sizeof payload) return {};
      payload[used++] = 16*a+b;
    }
    if (expected && used < expected) continue;
    if (!result.append(payload,used,format)) return {};
    result.valid = true;
    used = expected = 0;
  }
  return expected ? Codes{} : result;
}

constexpr void formatCode(uint16_t word, char *out) {
  out[0] = "PCBU"[word >> 14];
  out[1] = '0'+((word >> 12)&3);
  for (int i = 2; i < 5; ++i) out[i] = "0123456789ABCDEF"[(word >> (4*(4-i))) & 15];
  out[5] = 0;
}

enum Action { Scan, Clear };
struct Ticket {
  Action action;
  uint32_t session, revision, created;
};
struct Diagnostics {
  Codes codes;
  uint32_t session = 0, revision = 0, scanned = 0;
  const char *message = "TAP SCAN CODES";
  bool busy = false;
  constexpr bool emptyResult() const {
    return !busy && codes.valid && codes.count==0;
  }
  constexpr bool eligible(uint32_t now) const {
    return session && !busy && codes.valid && codes.count && now-scanned < 60000;
  }
  constexpr bool accepts(Ticket t, uint32_t now) const {
    return session && !busy && t.session == session && t.revision == revision &&
           now-t.created < 1500 && (t.action == Scan || eligible(now));
  }
};

constexpr bool authorize(Mode mode, bool connected, Ticket t, uint32_t session,
                         uint32_t now, const Reply &speed, const Reply &rpm) {
  return mode == Vehicle && connected && t.action == Clear && session &&
         session == t.session && now-t.created < 3000 &&
         allLines(speed,"410D00") && allLines(rpm,"410C0000");
}

// The demo timer never submits anything to the BLE worker.
constexpr uint32_t demoScanMs = 960;
struct DemoCodes {
  bool cleared = false;
  uint32_t start = 0;
  constexpr void begin(Diagnostics &d, uint32_t now) {
    d.codes = {};
    d.busy = true;
    d.message = "SCANNING CODES";
    start = now;
  }
  constexpr bool finish(Diagnostics &d, uint32_t now) {
    if (!d.busy || now-start < demoScanMs) return false;
    d.busy = false;
    d.codes = {};
    d.codes.valid = true;
    if (!cleared) {
      d.codes.items[0]=0x0302;
      d.codes.items[1]=0x0171;
      d.codes.count=2;
    }
    d.message = cleared ? "NO CODES FOUND" : "STORED";
    ++d.revision;
    d.scanned = now;
    return true;
  }
};

constexpr int holdLeft=67, holdRight=399, holdTop=209, holdBottom=305;
constexpr bool holdTarget(int x,int y) {
  return x>=holdLeft && x<=holdRight && y>=holdTop && y<=holdBottom;
}

// Keep the visible corners inside the round panel. The extra touch margin
// extends toward the bezel, below the retry message.
constexpr int cancelLeft=102, cancelTop=338, cancelWidth=262, cancelHeight=74;
constexpr int cancelHitTop=330;
static_assert(cancelHitTop>holdBottom, "Cancel and hold must be separate");
constexpr bool cancelTarget(int x,int y) {
  return x>=73 && x<=393 && y>=cancelHitTop && y<=431;
}

// A clear tap only opens the warning. A separate uninterrupted contact is required.
struct Confirmation {
  bool open = false, holding = false, retry = false, waitLift = false;
  constexpr void stopAttempt(bool released) {
    holding=false;
    retry=true;
    waitLift=!released;
    started=0;
  }
  uint32_t opened = 0, started = 0, session = 0, revision = 0;
  constexpr void arm(const Diagnostics &d, uint32_t now) {
    *this = Confirmation{};
    if (d.eligible(now)) {
      open = true; opened = now; session = d.session; revision = d.revision;
    }
  }
  constexpr void check(const Diagnostics &d, uint32_t now) {
    if (!d.eligible(now) || session != d.session || revision != d.revision ||
        now-opened >= 15000) open = holding = false;
  }
  constexpr bool contact(bool first, bool inside, uint32_t now) {
    if (!open || !inside || now-opened >= 15000) {
      open = holding = false;
      return false;
    }
    if (waitLift) return false;
    if (first) { started = now; holding = true; retry = false; }
    if (!holding || now-started < 3000) return false;
    open = holding = false;
    return true;
  }
};
} // namespace gauge
