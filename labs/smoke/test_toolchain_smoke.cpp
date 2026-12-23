#include <atomic>
#include <cassert>
#include <iostream>
#include <thread>
#include <vector>

int main() {
    constexpr int kThreads = 4;
    constexpr int kIters = 10'000;
    std::atomic<int> counter{0};

    {
        std::vector<std::jthread> workers;
        workers.reserve(kThreads);
        for (int i = 0; i < kThreads; ++i) {
            workers.emplace_back([&counter] {
                for (int j = 0; j < kIters; ++j) {
                    counter.fetch_add(1, std::memory_order_relaxed);
                }
            });
        }
    }

    assert(counter.load(std::memory_order_relaxed) == kThreads * kIters);
    std::cout << "[PASS] C++20 toolchain smoke OK, hw_threads="
              << std::thread::hardware_concurrency()
              << ", counter=" << counter.load() << '\n';
    return 0;
}
