#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "storage/project_layout.hpp"
#include "testing/unit_test.hpp"

using storage::layout::LayoutError;

TEST(project_layout_g0_two_slot_and_legacy) {
  EXPECT_EQ(
      storage::layout::validate(storage::layout::g0b1ccTwoSlotLayout) ==
          LayoutError::Ok,
      true
  );
  EXPECT_EQ(
      storage::layout::validate(storage::layout::g0b1ccDirectLayout) ==
          LayoutError::Ok,
      true
  );
  const auto &layout = storage::layout::g0b1ccTwoSlotLayout;
  EXPECT_EQ(layout.regions[1].offset, static_cast<uint32_t>(32U * 1024U));
  EXPECT_EQ(layout.regions[1].size, static_cast<uint32_t>(96U * 1024U));
  EXPECT_EQ(layout.regions[2].offset, static_cast<uint32_t>(128U * 1024U));
}

TEST(project_layout_rejects_overlap_capacity_alignment) {
  storage::layout::Layout overlap = storage::layout::g0b1ccTwoSlotLayout;
  overlap.regions[2].offset = 64U * 1024U;
  EXPECT_EQ(storage::layout::validate(overlap) == LayoutError::Overlap, true);
  storage::layout::Layout too_big = storage::layout::g0b1ccTwoSlotLayout;
  too_big.regions[3].size = 64U * 1024U;
  EXPECT_EQ(
      storage::layout::validate(too_big) == LayoutError::OutOfCapacity,
      true
  );
  storage::layout::Layout misaligned = storage::layout::g0b1ccTwoSlotLayout;
  misaligned.regions[1].offset = 32U * 1024U + 512U;
  EXPECT_EQ(
      storage::layout::validate(misaligned) == LayoutError::Misaligned,
      true
  );
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, project_layout_g0_two_slot_and_legacy);
  RUN_TEST(runner, project_layout_rejects_overlap_capacity_alignment);
  return runner.summary() ? 0 : 1;
}
