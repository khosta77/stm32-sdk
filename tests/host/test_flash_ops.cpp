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

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, flash_ops_validates_bounds_and_alignment);
  return runner.summary() ? 0 : 1;
}
