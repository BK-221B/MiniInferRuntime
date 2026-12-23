#include <sys/resource.h>

#include <algorithm>
#include <atomic>
#include <barrier>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>
inline void cpu_relax() noexcept { _mm_pause(); }
#else
inline void cpu_relax() noexcept { std::this_thread::yield(); }
#endif

namespace {

// TTAS (Test-and-Test-and-Set) 自旋锁：比纯 TAS 少很多无效缓存行独占请求
class SpinLock {
public:
    void lock() noexcept {
        for (;;) {
            if (!flag_.test_and_set(std::memory_order_acquire)) {
                return;
            }
            while (flag_.test(std::memory_order_relaxed)) {
                cpu_relax();
            }
        }
    }

    void unlock() noexcept { flag_.clear(std::memory_order_release); }

private:
    std::atomic_flag flag_ = ATOMIC_FLAG_INIT;
};

struct RusageDelta {
    double user_ms = 0.0;
    double sys_ms = 0.0;
    long vol_csw = 0;
    long invol_csw = 0;
};

RusageDelta diff_rusage(const rusage& before, const rusage& after) noexcept {
    auto to_ms = [](const timeval& tv) -> double {
        return static_cast<double>(tv.tv_sec) * 1000.0 +
               static_cast<double>(tv.tv_usec) / 1000.0;
    };
    return RusageDelta{
        .user_ms = to_ms(after.ru_utime) - to_ms(before.ru_utime),
        .sys_ms = to_ms(after.ru_stime) - to_ms(before.ru_stime),
        .vol_csw = after.ru_nvcsw - before.ru_nvcsw,
        .invol_csw = after.ru_nivcsw - before.ru_nivcsw,
    };
}

// 模拟不同长度的临界区纯 CPU 计算，禁止编译器优化掉
inline void burn_cycles(int work_iters, std::uint64_t& state) noexcept {
    std::uint64_t x = state;
    for (int i = 0; i < work_iters; ++i) {
        x = x * 6364136223846793005ULL + 1442695040888963407ULL;
    }
    state = x;
}

struct BenchResult {
    std::string_view lock_name;
    int threads = 0;
    int work_iters = 0;
    double wall_ms = 0.0;
    double mops = 0.0;
    std::uint64_t p50_ns = 0;
    std::uint64_t p99_ns = 0;
    std::uint64_t p999_ns = 0;
    RusageDelta ru{};
};

template <typename LockFn>
BenchResult run_bench(std::string_view name, int num_threads, int ops_per_thread, int work_iters,
                      LockFn&& do_critical_section) {
    std::vector<std::vector<std::uint64_t>> thread_latencies(static_cast<std::size_t>(num_threads));
    for (auto& v : thread_latencies) {
        v.reserve(static_cast<std::size_t>(ops_per_thread));
    }

    std::barrier start_gate(num_threads + 1);
    std::vector<std::jthread> workers;
    workers.reserve(static_cast<std::size_t>(num_threads));

    for (int tid = 0; tid < num_threads; ++tid) {
        workers.emplace_back([&, tid] {
            auto& samples = thread_latencies[static_cast<std::size_t>(tid)];
            start_gate.arrive_and_wait();
            for (int i = 0; i < ops_per_thread; ++i) {
                const auto t0 = std::chrono::steady_clock::now();
                do_critical_section(tid, i, work_iters);
                const auto t1 = std::chrono::steady_clock::now();
                samples.push_back(static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count()));
            }
        });
    }

    rusage ru_before{};
    rusage ru_after{};
    getrusage(RUSAGE_SELF, &ru_before);
    const auto wall_t0 = std::chrono::steady_clock::now();

    start_gate.arrive_and_wait();
    workers.clear();  // jthread 析构自动 join

    const auto wall_t1 = std::chrono::steady_clock::now();
    getrusage(RUSAGE_SELF, &ru_after);

    std::vector<std::uint64_t> all_lat;
    all_lat.reserve(static_cast<std::size_t>(num_threads) *
                    static_cast<std::size_t>(ops_per_thread));
    for (const auto& v : thread_latencies) {
        all_lat.insert(all_lat.end(), v.begin(), v.end());
    }
    std::sort(all_lat.begin(), all_lat.end());

    auto pct = [&](double p) -> std::uint64_t {
        if (all_lat.empty()) {
            return 0;
        }
        const auto idx = static_cast<std::size_t>(p * static_cast<double>(all_lat.size() - 1));
        return all_lat[idx];
    };

    const double wall_ms =
        std::chrono::duration<double, std::milli>(wall_t1 - wall_t0).count();
    const double total_ops =
        static_cast<double>(num_threads) * static_cast<double>(ops_per_thread);

    return BenchResult{
        .lock_name = name,
        .threads = num_threads,
        .work_iters = work_iters,
        .wall_ms = wall_ms,
        .mops = (total_ops / (wall_ms / 1000.0)) / 1e6,
        .p50_ns = pct(0.50),
        .p99_ns = pct(0.99),
        .p999_ns = pct(0.999),
        .ru = diff_rusage(ru_before, ru_after),
    };
}

void print_header() {
    std::cout << std::left << std::setw(22) << "Lock" << std::right << std::setw(5) << "Thr"
              << std::setw(6) << "Work" << std::setw(10) << "Wall(ms)" << std::setw(10) << "Mops/s"
              << std::setw(10) << "P50(ns)" << std::setw(10) << "P99(ns)" << std::setw(11)
              << "P99.9(ns)" << std::setw(10) << "VolCSW" << std::setw(10) << "InvCSW"
              << std::setw(10) << "CPU(usr/s)" << '\n';
    std::cout << std::string(114, '-') << '\n';
}

void print_row(const BenchResult& r) {
    std::cout << std::left << std::setw(22) << r.lock_name << std::right << std::setw(5)
              << r.threads << std::setw(6) << r.work_iters << std::setw(10) << std::fixed
              << std::setprecision(2) << r.wall_ms << std::setw(10) << std::setprecision(3)
              << r.mops << std::setw(10) << r.p50_ns << std::setw(10) << r.p99_ns << std::setw(11)
              << r.p999_ns << std::setw(10) << r.ru.vol_csw << std::setw(10) << r.ru.invol_csw
              << std::setw(10) << std::setprecision(0)
              << (std::to_string(static_cast<long>(r.ru.user_ms)) + "/" +
                  std::to_string(static_cast<long>(r.ru.sys_ms)))
              << '\n';
}

inline void do_not_optimize(std::uint64_t val) noexcept {
    asm volatile("" : : "r"(val) : "memory");
}

}  // namespace

int main() {
    const int hw = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    const std::vector<int> thread_counts = {2, hw, hw * 2};
    const std::vector<int> work_levels = {1, 200};  // 极短临界区 vs 中等临界区
    constexpr int kOpsPerThread = 50'000;

    std::cout << "=== Week 1: Lock Cost & Context Switch Micro-Benchmark ===\n";
    std::cout << "Hardware concurrency: " << hw << " vCPU, ops/thread: " << kOpsPerThread << "\n\n";
    print_header();

    for (int work : work_levels) {
        for (int threads : thread_counts) {
            // 1. std::mutex (独占写)
            {
                std::mutex mtx;
                std::uint64_t shared_state = 1;
                auto res = run_bench("std::mutex", threads, kOpsPerThread, work,
                                     [&](int, int, int w) {
                                         std::lock_guard<std::mutex> lk(mtx);
                                         burn_cycles(w, shared_state);
                                     });
                do_not_optimize(shared_state);
                print_row(res);
            }

            // 2. atomic_flag SpinLock (独占写)
            {
                SpinLock spin;
                std::uint64_t shared_state = 1;
                auto res = run_bench("SpinLock(TTAS)", threads, kOpsPerThread, work,
                                     [&](int, int, int w) {
                                         std::lock_guard<SpinLock> lk(spin);
                                         burn_cycles(w, shared_state);
                                     });
                do_not_optimize(shared_state);
                print_row(res);
            }

            // 3. std::shared_mutex (100% 独占写：看读写锁的额外开销)
            {
                std::shared_mutex smtx;
                std::uint64_t shared_state = 1;
                auto res = run_bench("shared_mutex(100%W)", threads, kOpsPerThread, work,
                                     [&](int, int, int w) {
                                         std::unique_lock<std::shared_mutex> lk(smtx);
                                         burn_cycles(w, shared_state);
                                     });
                do_not_optimize(shared_state);
                print_row(res);
            }

            // 4. std::shared_mutex (90% 读 + 10% 写：观察读多写少收益边界)
            {
                std::shared_mutex smtx;
                std::uint64_t shared_state = 1;
                auto res = run_bench("shared_mutex(90R/10W)", threads, kOpsPerThread, work,
                                     [&](int, int iter, int w) {
                                         if (iter % 10 == 0) {
                                             std::unique_lock<std::shared_mutex> lk(smtx);
                                             burn_cycles(w, shared_state);
                                         } else {
                                             std::shared_lock<std::shared_mutex> lk(smtx);
                                             std::uint64_t local = shared_state;
                                             burn_cycles(w, local);
                                             do_not_optimize(local);
                                         }
                                     });
                do_not_optimize(shared_state);
                print_row(res);
            }
            std::cout << '\n';
        }
    }

    return 0;
}
