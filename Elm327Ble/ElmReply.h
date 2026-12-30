#pragma once

// Plain C++14 so the same decoder can be checked without Arduino or Bluetooth.
namespace elm {
constexpr int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

// The ELM prompt, not a BLE packet boundary, ends a reply.
struct Reply {
  char text[256] = {};
  unsigned used = 0;
  bool ready = false;
  bool overflow = false;

  constexpr void add(char c) {
    if (ready) return;
    if (c == '>') ready = true;
    else if (used < sizeof(text) - 1) text[used++] = c;
    else overflow = true;
  }

  // Return the raw unsigned data or -1. Zero RPM is a valid result.
  constexpr int raw(int pid) const {
    if (!ready || overflow || (pid != 0x0C && pid != 0x05)) return -1;
    int bytes[4] = {};
    int digits = 0;
    bool valid = true;
    for (unsigned i = 0; i <= used; ++i) {
      char c = text[i];
      if (i == used || c == '\r' || c == '\n') {
        if (valid && bytes[0] == 0x41 && bytes[1] == pid) {
          if (pid == 0x0C && digits == 8) return 256 * bytes[2] + bytes[3];
          if (pid == 0x05 && digits == 6) return bytes[2];
        }
        // Skip echo, status lines and replies for other PIDs.
        digits = 0;
        valid = true;
      } else if (c != ' ' && c != '\t') {
        int nibble = hexDigit(c);
        if (nibble < 0 || digits == 8) valid = false;
        else {
          int &byteValue = bytes[digits / 2];
          byteValue = (digits % 2 == 0) ? nibble : 16 * byteValue + nibble;
          ++digits;
        }
      }
    }
    return -1;
  }
};

constexpr float rpm(int raw) { return raw / 4.0f; }
constexpr int coolantC(int raw) { return raw - 40; }
}  // namespace elm
