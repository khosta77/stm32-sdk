#ifndef EXAMPLES_UART_PROTOCOL_HPP
#define EXAMPLES_UART_PROTOCOL_HPP

#include <cstddef>
#include <cstdint>

namespace uart_protocol {

size_t formatTelemetry(char *out, size_t cap, uint32_t sensor_mv);
bool parseCommand(
    const char *line,
    size_t len,
    char *out,
    size_t cap,
    size_t &out_len
);

}  // namespace uart_protocol

namespace gcode {

struct MachineState {
  bool absolute{true};
  int32_t x{0};
  int32_t y{0};
};

size_t processLine(
    MachineState &state,
    const char *line,
    size_t len,
    char *out,
    size_t cap
);

}  // namespace gcode

#endif  // EXAMPLES_UART_PROTOCOL_HPP
