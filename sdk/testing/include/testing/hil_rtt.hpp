#ifndef STM32_SDK_TESTING_HIL_RTT_HPP
#define STM32_SDK_TESTING_HIL_RTT_HPP

#include <cstddef>
#include <cstdint>

// SEGGER-RTT-compatible up channel and RTT/1 event formatting for HIL
// firmware. Writing never blocks: a line that does not fit is dropped as a
// whole and counted in droppedCount(), so the host runner can distinguish a
// lossy stream from a clean one.

namespace testing::hil {

inline constexpr int kRttUpBuffers = 1;
inline constexpr int kRttDownBuffers = 1;

struct RttBuffer {
  const char *name;
  char *buffer;
  int32_t size;
  int32_t wr_off;
  int32_t rd_off;
  int32_t flags;
};

struct RttControlBlock {
  char id[16];
  int32_t max_up;
  int32_t max_down;
  RttBuffer up[kRttUpBuffers];
  RttBuffer down[kRttDownBuffers];
};

inline size_t formatStart(
    char *out,
    size_t cap,
    const char *build,
    const char *test,
    uint32_t seq
) {
  if (cap == 0) {
    return 0;
  }
  int n = __builtin_snprintf(
      out,
      cap,
      "RTT/1 BUILD %s TEST %s SEQ %lu START\n",
      build,
      test,
      static_cast<unsigned long>(seq)
  );
  return n > 0 ? static_cast<size_t>(n) : 0;
}

inline size_t formatInfo(
    char *out,
    size_t cap,
    const char *build,
    const char *test,
    uint32_t seq,
    const char *msg
) {
  if (cap == 0) {
    return 0;
  }
  int n = __builtin_snprintf(
      out,
      cap,
      "RTT/1 BUILD %s TEST %s SEQ %lu INFO %s\n",
      build,
      test,
      static_cast<unsigned long>(seq),
      msg
  );
  return n > 0 ? static_cast<size_t>(n) : 0;
}

inline size_t formatResult(
    char *out,
    size_t cap,
    const char *build,
    const char *test,
    uint32_t seq,
    const char *status,
    const char *check
) {
  if (cap == 0) {
    return 0;
  }
  int n = __builtin_snprintf(
      out,
      cap,
      "RTT/1 BUILD %s TEST %s SEQ %lu RESULT %s %s\n",
      build,
      test,
      static_cast<unsigned long>(seq),
      status,
      check
  );
  return n > 0 ? static_cast<size_t>(n) : 0;
}

inline size_t formatEnd(
    char *out,
    size_t cap,
    const char *build,
    const char *test,
    uint32_t seq,
    const char *status
) {
  if (cap == 0) {
    return 0;
  }
  int n = __builtin_snprintf(
      out,
      cap,
      "RTT/1 BUILD %s TEST %s SEQ %lu END %s\n",
      build,
      test,
      static_cast<unsigned long>(seq),
      status
  );
  return n > 0 ? static_cast<size_t>(n) : 0;
}

class RttEventSink {
public:
  explicit RttEventSink(RttControlBlock &block) : _block(block) {}

  [[nodiscard]] int32_t freeSpace() const {
    const RttBuffer &b = _block.up[0];
    const int32_t wr = b.wr_off;
    const int32_t rd = b.rd_off;
    const int32_t used = (wr >= rd) ? (wr - rd) : (b.size - rd + wr);
    return b.size - 1 - used;
  }

  bool writeLine(const char *line, size_t len) {
    if (len == 0 || len > 4095 || static_cast<int32_t>(len) > freeSpace()) {
      ++_dropped;
      return false;
    }
    RttBuffer &b = _block.up[0];
    for (size_t i = 0; i < len; ++i) {
      b.buffer[b.wr_off] = line[i];
      b.wr_off = (b.wr_off + 1) % b.size;
    }
    return true;
  }

  bool begin(const char *build, const char *test) {
    char line[128];
    const uint32_t seq = ++_seq;
    const size_t n = formatStart(line, sizeof(line), build, test, seq);
    return writeLine(line, n);
  }

  bool info(const char *build, const char *test, const char *msg) {
    char line[256];
    const uint32_t seq = ++_seq;
    const size_t n = formatInfo(line, sizeof(line), build, test, seq, msg);
    return writeLine(line, n);
  }

  bool result(
      const char *build,
      const char *test,
      const char *status,
      const char *check
  ) {
    char line[192];
    const uint32_t seq = ++_seq;
    const size_t n =
        formatResult(line, sizeof(line), build, test, seq, status, check);
    return writeLine(line, n);
  }

  bool end(const char *build, const char *test, const char *status) {
    char line[128];
    const uint32_t seq = ++_seq;
    const size_t n = formatEnd(line, sizeof(line), build, test, seq, status);
    return writeLine(line, n);
  }

  [[nodiscard]] uint32_t droppedCount() const { return _dropped; }
  [[nodiscard]] bool overflowed() const { return _dropped != 0; }

private:
  RttControlBlock &_block;
  uint32_t _seq{0};
  uint32_t _dropped{0};
};

}  // namespace testing::hil

extern "C" {
extern testing::hil::RttControlBlock _SEGGER_RTT;
}

#endif  // STM32_SDK_TESTING_HIL_RTT_HPP
