#include "queue/bounded_queue.hpp"

#include <atomic>
#include <cassert>
#include <chrono>
#include <future>
#include <iostream>
#include <latch>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

int g_failures = 0;

void report_failure(const char *expr, const char *file, int line) {
  ++g_failures;
  std::cerr << "  [FAIL] " << file << ":" << line
            << " expectation failed: " << expr << '\n';
}

// ===== 日志工具（与队列代码无关）=====
static std::mutex log_mutex;
static const auto t0 = std::chrono::steady_clock::now();

static void log(const char *who, const char *msg) {
  std::lock_guard<std::mutex> lk(log_mutex);
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0)
                .count();
  std::cout << "[" << ms << "ms] " << who << " : " << msg << std::endl;
}

#define EXPECT_TRUE(cond)                                                      \
  do {                                                                         \
    if (!(cond)) {                                                             \
      report_failure(#cond, __FILE__, __LINE__);                               \
    }                                                                          \
  } while (false)

#define EXPECT_FALSE(cond) EXPECT_TRUE(!(cond))
#define EXPECT_EQ(a, b) EXPECT_TRUE((a) == (b))

// -----------------------------------------------------------------------------
// 最小单线程冒烟测试（验证编译与基础接口连通）
// -----------------------------------------------------------------------------
void test_smoke_single_thread() {
  BoundedQueue<int> q(2);
  EXPECT_TRUE(q.push(1));
  EXPECT_TRUE(q.push(2));

  int v = 0;
  EXPECT_TRUE(q.pop(v));
  EXPECT_EQ(v, 1);
  EXPECT_TRUE(q.pop(v));
  EXPECT_EQ(v, 2);

  q.close();
  EXPECT_FALSE(q.push(3));
  EXPECT_FALSE(q.pop(v));
}

// -----------------------------------------------------------------------------
// 场景 1：容量 = 2，0/1 已入队，生产者 P 阻塞等待放 2；
// 确认 P 已真正进入 cv_not_full_.wait() 后调用 close()：
//   - 验证 P 返回 false
//   - 验证消费者仍能按序取出 0、1，随后再取返回 false 退出
// -----------------------------------------------------------------------------
void test_full_queue_close_and_drain() {
  BoundedQueue<int> q(2);

  // ---- Step 1: 填满 [0, 1] ----
  assert(q.push(0));
  log("main", "push(0) -> true");
  assert(q.push(1));
  log("main", "push(1) -> true   （容量已满）");

  // ---- Step 2: 启动生产者 P ----
  std::promise<void> p_started;
  auto p_future = std::async(std::launch::async, [&]() {
    log("P   ", "线程启动，准备 push(2)");
    p_started.set_value(); // 通知主线程：P 已跑起来
    log("P   ", "调用 push(2)，预期阻塞在 cv_not_full_.wait()");
    bool r = q.push(2);
    log("P   ", r ? "push(2) -> true（被唤醒后成功）"
                  : "push(2) -> false（被 close 唤醒后返回）");
    return r;
  });
  log("main", "已启动生产者 P，等待其启动信号");
  p_started.get_future().wait();
  log("main", "收到 P 启动信号，sleep 100ms 让 P 进入 wait");

  // ---- Step 3: 确认 P 真正进入 wait ----
  std::this_thread::sleep_for(std::chrono::milliseconds(100));

  auto st = p_future.wait_for(std::chrono::milliseconds(200));
  log("main",
      st == std::future_status::timeout
          ? "wait_for(200ms) 返回 timeout => P 仍在阻塞等待（已进入 wait）"
          : "wait_for(200ms) 返回 ready => P 意外地没阻塞！");

  bool closed_now = q.is_closed();
  log("main", closed_now ? "is_closed() -> true"
                         : "is_closed() -> false（主线程能立即拿锁，说明 P "
                           "已释放 mutex 进入 wait）");

  // ---- Step 4: close() ----
  log("main", "调用 close()");
  bool c = q.close();
  log("main", c ? "close() 返回 true（首次关闭）" : "close() 返回 false");

  // 仅为日志可读性：让 P 先打印"返回 false"再让主线程 pop
  std::this_thread::sleep_for(std::chrono::milliseconds(50));

  // ---- Step 5: 验证 P 返回 false ----
  bool p_result = p_future.get();
  log("main",
      p_result ? "P 返回 true（不符合预期）" : "P 返回 false（符合预期）");
  assert(p_result == false);

  // ---- Step 6: 消费者按序取 0、1 ----
  int v = -1;
  bool ok = q.pop(v);
  log("main", ok ? (std::string("pop -> ") + std::to_string(v)).c_str()
                 : "pop -> false");
  assert(ok && v == 0);

  ok = q.pop(v);
  log("main", ok ? (std::string("pop -> ") + std::to_string(v)).c_str()
                 : "pop -> false");
  assert(ok && v == 1);

  // ---- Step 7: 已空且已关闭 -> pop 返回 false ----
  ok = q.pop(v);
  log("main", ok ? "pop -> true（不符合预期）"
                 : "pop -> false（队列空且已关闭，退出）");
  assert(ok == false);

  log("main", "=== PASS ===");
}

// -----------------------------------------------------------------------------
// TODO 2（场景 2）：空队列，2 个消费者阻塞在 pop()；
// 调用 close() 后，验证 2 个消费者均返回 false 并正常退出（触发 5s
// 超时即死锁失败）。
// -----------------------------------------------------------------------------
void test_empty_queue_two_consumers_close() {
  std::cout << "  [TODO] 请补充场景 2：空队列双消费者阻塞 pop 后 close\n";
}

// -----------------------------------------------------------------------------
// TODO 3：幂等关闭——连续调用两次 close()，验证不崩溃、不死锁、后续 push 均返回
// false。
// -----------------------------------------------------------------------------
void test_double_close_idempotent() {
  std::cout << "  [TODO] 请补充场景 3：连续 close 两次幂等性验证\n";
}

// -----------------------------------------------------------------------------
// TODO 4（TSan 专测）：多线程并发调用 close() 与 is_closed()，
// 用 ctest --preset debug-tsan 观察是否存在数据竞争。
// -----------------------------------------------------------------------------
void test_concurrent_close_and_is_closed() {
  std::cout
      << "  [TODO] 请补充场景 4：并发 close() + is_closed() 的 TSan 竞争测试\n";
}

struct TestCase {
  const char *name;
  void (*fn)();
};

void fetch_user(int id) {
  std::this_thread::sleep_for(std::chrono::milliseconds(1000));
  if (id == -1) {
    throw std::runtime_error("Network timeout");
  }
  log("fetch_user", std::to_string(id).c_str());
}

void fetch_orders(int id) {
  std::this_thread::sleep_for(std::chrono::milliseconds(2000));
  log("fetch_orders", std::to_string(id).c_str());
}

void test_future() {
  std::future<void> fut_user = std::async(std::launch::async, fetch_user, -1);
  std::future<void> fut_orders =
      std::async(std::launch::async, fetch_orders, 1);

  while (fut_user.wait_for(std::chrono::milliseconds(500)) ==
         std::future_status::timeout) {
    log("main", "Still loading user...");
  }

  try {
    fut_user.get(); // 真正触发异常重抛
  } catch (const std::runtime_error &e) {
    log("main", e.what());
  }

  while (fut_orders.wait_for(std::chrono::milliseconds(500)) ==
         std::future_status::timeout) {
    log("main", "Still loading orders...");
  }

  try {
    fut_orders.get();
  } catch (const std::runtime_error &e) {
    log("main", e.what());
  }
}

} // namespace

int main() {
  const std::vector<TestCase> cases = {
      {"smoke_single_thread", test_smoke_single_thread},
      {"test_future", test_future},
      {"full_queue_close_and_drain", test_full_queue_close_and_drain},
      {"empty_queue_two_consumers_close", test_empty_queue_two_consumers_close},
      {"double_close_idempotent", test_double_close_idempotent},
      {"concurrent_close_and_is_closed", test_concurrent_close_and_is_closed},
  };

  for (const auto &tc : cases) {
    const int before = g_failures;
    std::cout << "[RUN ] " << tc.name << '\n';
    tc.fn();
    std::cout << (g_failures == before ? "[PASS] " : "[FAIL] ") << tc.name
              << '\n';
  }

  if (g_failures != 0) {
    std::cerr << "\nTotal failures: " << g_failures << '\n';
    return 1;
  }
  std::cout << "\nAll test cases completed with 0 failures.\n";
  return 0;
}
