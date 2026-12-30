#pragma once
#include "ElmReply.h"

namespace elm {
// Defaults, echo off, linefeeds off, headers off, automatic protocol.
constexpr const char *setupCommands[] = {"ATD", "ATE0", "ATL0", "ATH0", "ATSP0"};

constexpr bool space(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// Accept a single OK, optionally preceded by the command echo.
constexpr bool acknowledged(const char *command, const Reply &reply) {
  if (!reply.ready || reply.overflow) return false;
  const char *p = reply.text;
  const char *end = p + reply.used;
  while (p < end && space(*p)) ++p;
  if (p < end && *p == 'A') {
    while (*command) {
      if (p == end || *p++ != *command++) return false;
    }
    if (p == end || (*p != '\r' && *p != '\n')) return false;
    while (p < end && space(*p)) ++p;
  }
  if (end - p < 2 || p[0] != 'O' || p[1] != 'K') return false;
  p += 2;
  while (p < end && space(*p)) ++p;
  return p == end;
}

struct Startup {
  unsigned step = 0;
  bool failed = false;

  constexpr const char *next() const {
    return failed || step == sizeof(setupCommands) / sizeof(*setupCommands)
      ? nullptr : setupCommands[step];
  }

  constexpr void accept(const Reply &reply) {
    if (!next()) return;
    if (reply.overflow) failed = true;
    else if (!reply.ready) return;
    else if (!acknowledged(next(), reply)) failed = true;
    else ++step;
  }
};
}  // namespace elm
