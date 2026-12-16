#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "testing/unit_test.hpp"

import system.work_queue;

using system::WorkItem;
using system::WorkQueue;

namespace {
struct RunLog {
  int ids[16]{};
  size_t count{0};
};

struct Job {
  RunLog *log;
  int id;
  void run() { log->ids[log->count++] = id; }
};
}  // namespace

TEST(work_queue_schedule_order_and_priority) {
  WorkQueue q;
  RunLog log;
  Job a{&log, 1};
  Job b{&log, 2};
  Job c{&log, 3};
  WorkItem ia = WorkItem::bind<&Job::run>(a);
  WorkItem ib = WorkItem::bind<&Job::run>(b);
  WorkItem ic = WorkItem::bind<&Job::run>(c);
  q.scheduleAt(ia, 20, false);
  q.scheduleAt(ib, 10, false);
  q.schedulePriority(ic);
  EXPECT_EQ(q.pending(), true);
  EXPECT_EQ(q.runOnce(), static_cast<size_t>(3));
  EXPECT_EQ(log.ids[0], 3);
  EXPECT_EQ(log.ids[1], 2);
  EXPECT_EQ(log.ids[2], 1);
  EXPECT_EQ(q.pending(), false);
}

TEST(work_queue_reschedule_is_idempotent_and_cancel) {
  WorkQueue q;
  RunLog log;
  Job a{&log, 7};
  Job b{&log, 8};
  WorkItem ia = WorkItem::bind<&Job::run>(a);
  WorkItem ib = WorkItem::bind<&Job::run>(b);
  q.schedule(ia);
  q.schedule(ia);
  q.schedule(ia);
  EXPECT_EQ(ia.queued(), true);
  q.cancel(ib);
  uint32_t due = 0;
  EXPECT_EQ(q.nextDue(due), true);
  EXPECT_EQ(q.runOnce(), static_cast<size_t>(1));
  EXPECT_EQ(log.count, static_cast<size_t>(1));
  EXPECT_EQ(log.ids[0], 7);
  EXPECT_EQ(ia.queued(), false);
}

TEST(work_queue_due_ticks_and_periodic_rearm) {
  WorkQueue q;
  RunLog log;
  Job a{&log, 1};
  Job b{&log, 2};
  WorkItem ia = WorkItem::bind<&Job::run>(a);
  WorkItem ib = WorkItem::bind<&Job::run>(b);
  ia.setPeriodTicks(5);
  q.scheduleAfter(ia, 10, 2);
  q.scheduleAfter(ib, 10, 10);
  EXPECT_EQ(q.runDue(11), static_cast<size_t>(0));
  EXPECT_EQ(q.runDue(12), static_cast<size_t>(1));
  EXPECT_EQ(log.ids[0], 1);
  EXPECT_EQ(q.pending(), true);
  EXPECT_EQ(q.runDue(17), static_cast<size_t>(1));
  EXPECT_EQ(q.runDue(22), static_cast<size_t>(2));
  EXPECT_EQ(log.ids[1], 1);
  EXPECT_EQ(log.ids[2], 2);
  EXPECT_EQ(q.pending(), true);
  q.cancel(ia);
  EXPECT_EQ(q.pending(), false);
}

TEST(work_queue_many_items_no_duplicates) {
  WorkQueue q;
  RunLog log;
  Job jobs[8] = {
      {&log, 0},
      {&log, 1},
      {&log, 2},
      {&log, 3},
      {&log, 4},
      {&log, 5},
      {&log, 6},
      {&log, 7}
  };
  WorkItem items[8] = {
      WorkItem::bind<&Job::run>(jobs[0]),
      WorkItem::bind<&Job::run>(jobs[1]),
      WorkItem::bind<&Job::run>(jobs[2]),
      WorkItem::bind<&Job::run>(jobs[3]),
      WorkItem::bind<&Job::run>(jobs[4]),
      WorkItem::bind<&Job::run>(jobs[5]),
      WorkItem::bind<&Job::run>(jobs[6]),
      WorkItem::bind<&Job::run>(jobs[7]),
  };
  for (size_t round = 0; round < 3; ++round) {
    for (size_t i = 0; i < 8; ++i) {
      q.schedule(items[i]);
    }
  }
  EXPECT_EQ(q.runOnce(), static_cast<size_t>(8));
  EXPECT_EQ(log.count, static_cast<size_t>(8));
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, work_queue_schedule_order_and_priority);
  RUN_TEST(runner, work_queue_reschedule_is_idempotent_and_cancel);
  RUN_TEST(runner, work_queue_due_ticks_and_periodic_rearm);
  RUN_TEST(runner, work_queue_many_items_no_duplicates);
  return runner.summary() ? 0 : 1;
}
