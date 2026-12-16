#include "testing/hil_rtt.hpp"

namespace {
char g_rttUpBuffer[1024];

testing::hil::RttControlBlock makeControlBlock() {
  testing::hil::RttControlBlock block{};
  const char id[] = "SEGGER RTT";
  for (unsigned i = 0; i < sizeof(block.id); ++i) {
    block.id[i] = i < sizeof(id) ? id[i] : '\0';
  }
  block.max_up = testing::hil::kRttUpBuffers;
  block.max_down = testing::hil::kRttDownBuffers;
  block.up[0].name = "hil";
  block.up[0].buffer = g_rttUpBuffer;
  block.up[0].size = static_cast<int32_t>(sizeof(g_rttUpBuffer));
  block.down[0].name = "hil-in";
  block.down[0].buffer = nullptr;
  block.down[0].size = 0;
  return block;
}
}  // namespace

extern "C" {
testing::hil::RttControlBlock _SEGGER_RTT = makeControlBlock();
}
