#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "testing/hil_rtt.hpp"
#include "testing/unit_test.hpp"

import driver.types;

using testing::hil::RttControlBlock;
using testing::hil::RttEventSink;

namespace {
char g_buf[512];

RttControlBlock makeBlock() {
  RttControlBlock block{};
  block.max_up = 1;
  block.max_down = 1;
  block.up[0].name = "test";
  block.up[0].buffer = g_buf;
  block.up[0].size = static_cast<int32_t>(sizeof(g_buf));
  return block;
}

size_t readAll(RttControlBlock &block, char *out, size_t cap) {
  auto &b = block.up[0];
  size_t n = 0;
  while (b.rd_off != b.wr_off && n < cap) {
    out[n++] = b.buffer[b.rd_off];
    b.rd_off = (b.rd_off + 1) % b.size;
  }
  return n;
}
}  // namespace

TEST(hil_rtt_formats_full_event_stream) {
  RttControlBlock block = makeBlock();
  RttEventSink sink{block};
  EXPECT_EQ(sink.begin("build1", "clock-hsi"), true);
  EXPECT_EQ(sink.info("build1", "clock-hsi", "checking"), true);
  EXPECT_EQ(sink.result("build1", "clock-hsi", "PASS", "clock-16mhz"), true);
  EXPECT_EQ(sink.end("build1", "clock-hsi", "PASS"), true);
  EXPECT_EQ(sink.overflowed(), false);
  char out[512];
  const size_t n = readAll(block, out, sizeof(out));
  out[n] = '\0';
  const char *expected =
      "RTT/1 BUILD build1 TEST clock-hsi SEQ 1 START\n"
      "RTT/1 BUILD build1 TEST clock-hsi SEQ 2 INFO checking\n"
      "RTT/1 BUILD build1 TEST clock-hsi SEQ 3 RESULT PASS clock-16mhz\n"
      "RTT/1 BUILD build1 TEST clock-hsi SEQ 4 END PASS\n";
  EXPECT_EQ(std::strcmp(out, expected), 0);
}

TEST(hil_rtt_overflow_drops_complete_lines) {
  RttControlBlock block = makeBlock();
  block.up[0].size = 64;
  RttEventSink sink{block};
  uint32_t dropped = 0;
  for (int i = 0; i < 20; ++i) {
    if (!sink.info("b", "t", "0123456789")) {
      ++dropped;
    }
  }
  EXPECT_EQ(dropped > 0, true);
  EXPECT_EQ(sink.droppedCount(), dropped);
  EXPECT_EQ(sink.overflowed(), true);
  char out[512];
  const size_t n = readAll(block, out, sizeof(out));
  EXPECT_EQ(n > 0, true);
  EXPECT_EQ(out[n - 1], '\n');
}

TEST(hil_rtt_control_block_identity) {
  RttControlBlock block = makeBlock();
  EXPECT_EQ(block.max_up, 1);
  EXPECT_EQ(block.up[0].size, 512);
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, hil_rtt_formats_full_event_stream);
  RUN_TEST(runner, hil_rtt_overflow_drops_complete_lines);
  RUN_TEST(runner, hil_rtt_control_block_identity);
  return runner.summary() ? 0 : 1;
}
