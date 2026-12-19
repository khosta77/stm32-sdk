#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "testing/unit_test.hpp"

import driver.types;
import driver.flash_ops;

using driver::Status;
using driver::flash_ops::G0b1Geometry;

TEST(flash_ops_validates_bounds_and_alignment) {
  EXPECT_EQ(
      driver::flash_ops::validateRead(
          G0b1Geometry::BASE,
          16,
          G0b1Geometry::BASE,
          G0b1Geometry::CAPACITY
      ),
      Status::Ok
  );
  EXPECT_EQ(
      driver::flash_ops::validateRead(
          G0b1Geometry::BASE + G0b1Geometry::CAPACITY,
          1,
          G0b1Geometry::BASE,
          G0b1Geometry::CAPACITY
      ),
      Status::InvalidArg
  );
  EXPECT_EQ(
      driver::flash_ops::validateWrite(
          G0b1Geometry::BASE + 0x10000U,
          16,
          G0b1Geometry::BASE,
          G0b1Geometry::CAPACITY,
          8
      ),
      Status::Ok
  );
  EXPECT_EQ(
      driver::flash_ops::validateWrite(
          G0b1Geometry::BASE + 4U,
          16,
          G0b1Geometry::BASE,
          G0b1Geometry::CAPACITY,
          8
      ),
      Status::InvalidArg
  );
  EXPECT_EQ(
      driver::flash_ops::validateWrite(
          G0b1Geometry::BASE,
          10,
          G0b1Geometry::BASE,
          G0b1Geometry::CAPACITY,
          8
      ),
      Status::InvalidArg
  );
  EXPECT_EQ(
      driver::flash_ops::validateErasePage(
          G0b1Geometry::BASE + 2048U,
          G0b1Geometry::BASE,
          G0b1Geometry::CAPACITY,
          2048
      ),
      Status::Ok
  );
  EXPECT_EQ(
      driver::flash_ops::validateErasePage(
          G0b1Geometry::BASE + 1024U,
          G0b1Geometry::BASE,
          G0b1Geometry::CAPACITY,
          2048
      ),
      Status::InvalidArg
  );
  EXPECT_EQ(
      driver::flash_ops::validateSector(127, G0b1Geometry::PAGE_COUNT),
      Status::Ok
  );
  EXPECT_EQ(
      driver::flash_ops::validateSector(128, G0b1Geometry::PAGE_COUNT),
      Status::InvalidArg
  );
}

TEST(g0_flash_page_bank_and_swap_decode) {
  const auto single = driver::flash_ops::g0b1PageForAddress(
      G0b1Geometry::BASE + 2048U * 7U,
      false,
      false
  );
  EXPECT_EQ(single.ok(), true);
  EXPECT_EQ(single.value().logicalPage, static_cast<uint32_t>(7));
  EXPECT_EQ(single.value().bank, static_cast<uint32_t>(0));
  EXPECT_EQ(single.value().pageNumber, static_cast<uint32_t>(7));

  const auto dualFirst =
      driver::flash_ops::g0b1PageForAddress(G0b1Geometry::BASE, true, false);
  EXPECT_EQ(dualFirst.ok(), true);
  EXPECT_EQ(dualFirst.value().bank, static_cast<uint32_t>(0));
  EXPECT_EQ(dualFirst.value().pageNumber, static_cast<uint32_t>(0));

  const auto dualSecond = driver::flash_ops::g0b1PageForAddress(
      G0b1Geometry::BASE + 128U * 1024U + 2048U * 3U,
      true,
      false
  );
  EXPECT_EQ(dualSecond.ok(), true);
  EXPECT_EQ(dualSecond.value().bank, static_cast<uint32_t>(1));
  EXPECT_EQ(dualSecond.value().pageNumber, static_cast<uint32_t>(3));
  EXPECT_EQ(dualSecond.value().logicalPage, static_cast<uint32_t>(67));

  const auto swapped = driver::flash_ops::g0b1PageForAddress(
      G0b1Geometry::BASE + 2048U * 2U,
      true,
      true
  );
  EXPECT_EQ(swapped.ok(), true);
  EXPECT_EQ(swapped.value().bank, static_cast<uint32_t>(1));
  EXPECT_EQ(swapped.value().pageNumber, static_cast<uint32_t>(2));

  const auto swappedSecond = driver::flash_ops::g0b1PageForAddress(
      G0b1Geometry::BASE + 128U * 1024U,
      true,
      true
  );
  EXPECT_EQ(swappedSecond.value().bank, static_cast<uint32_t>(0));

  EXPECT_EQ(
      driver::flash_ops::g0b1PageForAddress(
          G0b1Geometry::BASE + 4U,
          true,
          false
      )
          .status(),
      Status::InvalidArg
  );
  EXPECT_EQ(
      driver::flash_ops::g0b1PageForAddress(
          G0b1Geometry::BASE + G0b1Geometry::CAPACITY,
          true,
          false
      )
          .status(),
      Status::InvalidArg
  );
  EXPECT_EQ(
      driver::flash_ops::g0b1PageForIndex(128U, true, false).status(),
      Status::InvalidArg
  );
  EXPECT_EQ(
      driver::flash_ops::g0b1PageForIndex(127U, true, true).value().pageNumber,
      static_cast<uint32_t>(63)
  );
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, flash_ops_validates_bounds_and_alignment);
  RUN_TEST(runner, g0_flash_page_bank_and_swap_decode);
  return runner.summary() ? 0 : 1;
}
