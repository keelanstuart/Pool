// Pool stress test: blocking batches, WaitForAllTasks semantics, shutdown
// churn and a throwing task. Build with -fsanitize=thread to check for races:
//   g++ -std=c++20 -O1 -g -fsanitize=thread -DPOOL_STATIC -IInclude Tests/PoolStress.cpp Source/Pool.cpp -pthread
#include <Pool.h>
#include <stdexcept>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
using namespace std::chrono_literals;
int main() {
  // 1. Blocking multi-task: every task runs once, results visible after return.
  {
    auto* p = pool::IThreadPool::Create(4);
    for (int round = 0; round < 200; ++round) {
      std::atomic<int> sum{0};
      p->RunTask([&](size_t i) { sum += int(i); return pool::IThreadPool::OK; }, 100, true);
      if (sum != 4950) { std::printf("blocking: wrong sum %d\n", sum.load()); return 1; }
    }
    p->Release();
    std::printf("1 blocking RunTask: ok\n");
  }
  int early = 0;
  // 2. WaitForAllTasks: are running tasks finished when it returns?
  {
    auto* p = pool::IThreadPool::Create(4);
    for (int round = 0; round < 20; ++round) {
      std::atomic<int> done{0};
      p->RunTask([&](size_t) { std::this_thread::sleep_for(20ms); ++done; return pool::IThreadPool::OK; }, 4, false);
      p->WaitForAllTasks();
      if (done != 4) ++early;
    }
    p->Release();
    std::printf("2 WaitForAllTasks returned before tasks finished in %d of 20 rounds\n", early);
  }
  // 3. Create/Release churn (shutdown races).
  {
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 2000; ++i) {
      auto* p = pool::IThreadPool::Create(3);
      p->RunTask([](size_t) { return pool::IThreadPool::OK; }, 3, false);
      p->Release();
    }
    std::printf("3 2000 create/release cycles: ok (%.1f s)\n",
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
  }
  // 4. A throwing task must not end the process or hang a blocking caller.
  {
    auto* p = pool::IThreadPool::Create(2);
    p->RunTask([](size_t i) { if (i == 3) throw std::runtime_error("boom"); return pool::IThreadPool::OK; }, 8, true);
    p->Release();
    std::printf("4 throwing task: ok\n");
  }
  return early == 0 ? 0 : 1;
}
