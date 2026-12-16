#include "uart_protocol.hpp"

namespace uart_protocol {

size_t formatTelemetry(char *out, size_t cap, uint32_t sensor_mv) {
  if (out == nullptr || cap == 0) {
    return 0;
  }
  const int n = __builtin_snprintf(
      out,
      cap,
      "TELEMETRY mv=%lu\r\n",
      static_cast<unsigned long>(sensor_mv)
  );
  return n > 0 ? static_cast<size_t>(n) : 0;
}

bool parseCommand(
    const char *line,
    size_t len,
    char *out,
    size_t cap,
    size_t &out_len
) {
  out_len = 0;
  if (line == nullptr || out == nullptr || cap == 0) {
    return false;
  }
  const char *prefix = "G0";
  for (size_t i = 0; i < 2 && i < len; ++i) {
    if (line[i] != prefix[i]) {
      out_len = formatTelemetry(out, cap, 0);
      return false;
    }
  }
  out_len = formatTelemetry(out, cap, 3300);
  return true;
}

}  // namespace uart_protocol

namespace gcode {
namespace {

bool isSpace(char c) {
  return c == ' ' || c == '\t' || c == '\r';
}

bool parseWord(
    const char *line,
    size_t len,
    size_t &pos,
    char &letter,
    int32_t &value
) {
  while (pos < len && isSpace(line[pos])) {
    ++pos;
  }
  if (pos >= len) {
    return false;
  }
  letter = line[pos++];
  if (letter >= 'a' && letter <= 'z') {
    letter = static_cast<char>(letter - 'a' + 'A');
  }
  bool negative = false;
  if (pos < len && (line[pos] == '-' || line[pos] == '+')) {
    negative = line[pos] == '-';
    ++pos;
  }
  if (pos >= len || line[pos] < '0' || line[pos] > '9') {
    return false;
  }
  int32_t v = 0;
  while (pos < len && line[pos] >= '0' && line[pos] <= '9') {
    v = v * 10 + (line[pos] - '0');
    ++pos;
  }
  value = negative ? -v : v;
  return true;
}

}  // namespace

size_t processLine(
    MachineState &state,
    const char *line,
    size_t len,
    char *out,
    size_t cap
) {
  if (line == nullptr || out == nullptr || cap == 0) {
    return 0;
  }
  size_t pos = 0;
  char letter = 0;
  int32_t code = 0;
  if (!parseWord(line, len, pos, letter, code) || letter != 'G') {
    return static_cast<size_t>(
        __builtin_snprintf(out, cap, "error bad-command\n")
    );
  }
  if (code == 90) {
    state.absolute = true;
  } else if (code == 91) {
    state.absolute = false;
  } else if (code == 0 || code == 1) {
    int32_t x = state.x;
    int32_t y = state.y;
    bool have_x = false;
    bool have_y = false;
    while (pos < len) {
      while (pos < len && isSpace(line[pos])) {
        ++pos;
      }
      if (pos >= len) {
        break;
      }
      char field = 0;
      int32_t value = 0;
      if (!parseWord(line, len, pos, field, value)) {
        return static_cast<size_t>(
            __builtin_snprintf(out, cap, "error bad-argument\n")
        );
      }
      if (field == 'X') {
        x = state.absolute ? value : state.x + value;
        have_x = true;
      } else if (field == 'Y') {
        y = state.absolute ? value : state.y + value;
        have_y = true;
      } else {
        return static_cast<size_t>(
            __builtin_snprintf(out, cap, "error bad-field\n")
        );
      }
    }
    if (!have_x && !have_y) {
      return static_cast<size_t>(
          __builtin_snprintf(out, cap, "error missing-axis\n")
      );
    }
    state.x = x;
    state.y = y;
  } else {
    return static_cast<size_t>(
        __builtin_snprintf(out, cap, "error unsupported\n")
    );
  }
  const int n = __builtin_snprintf(
      out,
      cap,
      "ok X=%ld Y=%ld %s\n",
      static_cast<long>(state.x),
      static_cast<long>(state.y),
      state.absolute ? "G90" : "G91"
  );
  return n > 0 ? static_cast<size_t>(n) : 0;
}

}  // namespace gcode
