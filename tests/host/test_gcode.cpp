#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "testing/unit_test.hpp"
#include "uart_protocol.hpp"

namespace {
size_t run(gcode::MachineState &state, const char *cmd, char *out, size_t cap) {
  return gcode::processLine(state, cmd, std::strlen(cmd), out, cap);
}
}  // namespace

TEST(gcode_absolute_and_relative_moves) {
  gcode::MachineState state;
  char out[64];
  size_t n = run(state, "G90", out, sizeof(out));
  out[n] = '\0';
  EXPECT_EQ(std::strcmp(out, "ok X=0 Y=0 G90\n"), 0);
  n = run(state, "G1 X10 Y20", out, sizeof(out));
  out[n] = '\0';
  EXPECT_EQ(std::strcmp(out, "ok X=10 Y=20 G90\n"), 0);
  n = run(state, "G91", out, sizeof(out));
  out[n] = '\0';
  EXPECT_EQ(std::strcmp(out, "ok X=10 Y=20 G91\n"), 0);
  n = run(state, "G1 X5 Y-5", out, sizeof(out));
  out[n] = '\0';
  EXPECT_EQ(std::strcmp(out, "ok X=15 Y=15 G91\n"), 0);
  EXPECT_EQ(state.absolute, false);
  EXPECT_EQ(state.x, 15);
  EXPECT_EQ(state.y, 15);
}

TEST(gcode_rejects_bad_commands) {
  gcode::MachineState state;
  char out[64];
  size_t n = run(state, "M3", out, sizeof(out));
  out[n] = '\0';
  EXPECT_EQ(std::strcmp(out, "error bad-command\n"), 0);
  n = run(state, "G1 X", out, sizeof(out));
  out[n] = '\0';
  EXPECT_EQ(std::strcmp(out, "error bad-argument\n"), 0);
  n = run(state, "G1 Z4", out, sizeof(out));
  out[n] = '\0';
  EXPECT_EQ(std::strcmp(out, "error bad-field\n"), 0);
  n = run(state, "G1", out, sizeof(out));
  out[n] = '\0';
  EXPECT_EQ(std::strcmp(out, "error missing-axis\n"), 0);
}

TEST(gcode_unsupported_code) {
  gcode::MachineState state;
  char out[64];
  size_t n = run(state, "G28", out, sizeof(out));
  out[n] = '\0';
  EXPECT_EQ(std::strcmp(out, "error unsupported\n"), 0);
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, gcode_absolute_and_relative_moves);
  RUN_TEST(runner, gcode_rejects_bad_commands);
  RUN_TEST(runner, gcode_unsupported_code);
  return runner.summary() ? 0 : 1;
}
