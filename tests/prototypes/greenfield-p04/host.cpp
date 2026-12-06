// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/signal.h"
#include "caors/execution/manual_executor.h"
#include "caors/meta/property.h"
#include "caors/platform/shared_library.h"
#include "fixture.h"

#include <algorithm>
#include <array>
#include <barrier>
#include <chrono>
#include <cstdio>
#include <latch>
#include <mutex>
#include <semaphore>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace {
using namespace p04;
using caors::platform::shared_library;
struct host_observation : observation {
  std::binary_semaphore entered{0}, resume{0};
  host_observation() {
    // 等待与唤醒由同一映像执行；插件任务在回调返回后才退出。
    pause_task = [](observation& base) noexcept {
      auto& self = static_cast<host_observation&>(base);
      self.entered.release();
      self.resume.acquire();
    };
  }
};
enum class source { storage, object, resource, registry, plan, event, task, count };
class unload_gate;
class ticket {
  friend class unload_gate;
  unload_gate* owner_{};
  source kind_{};
  ticket(unload_gate* owner, source kind) noexcept : owner_(owner), kind_(kind) {}

public:
  ticket(const ticket&);
  ticket(ticket&& other) noexcept
      : owner_(std::exchange(other.owner_, nullptr)), kind_(other.kind_) {}
  ~ticket();
};
constexpr unsigned bit(source s) { return 1U << static_cast<unsigned>(s); }
constexpr unsigned scope_busy = bit(source::count);
constexpr unsigned all_sources = scope_busy - 1;
constexpr unsigned close_failed = scope_busy << 1;

void check(bool ok, const char* message) {
  if (!ok)
    throw std::runtime_error(message);
}

// 宿主独占加载器和关闭操作；工作线程可以申请或释放凭证。
class unload_gate {
public:
  unload_gate(shared_library& image, bool leased) : image_(image), leased_(leased) {}
  std::optional<ticket> acquire(source s) {
    std::lock_guard guard(mutex_);
    if (!accepting_)
      return std::nullopt;
    if (leased_)
      ++references_[static_cast<unsigned>(s)];
    return ticket{leased_ ? this : nullptr, s};
  }
  unsigned try_close() {
    {
      std::lock_guard guard(mutex_);
      accepting_ = false;
      if (!leased_ && !quiescent_)
        return scope_busy;
      unsigned busy{};
      for (unsigned i = 0; i < references_.size(); ++i)
        if (references_[i] != 0)
          busy |= 1U << i;
      if (busy)
        return busy;
    }
    // 不在准入锁内执行 DLL 的静态析构。
    return image_.close() ? 0 : close_failed;
  }
  void scope_finished() { quiescent_ = true; }
  unsigned expected(unsigned mask) const { return leased_ ? mask : scope_busy; }

private:
  shared_library& image_;
  bool leased_;
  std::mutex mutex_;
  bool accepting_{true}, quiescent_{false};
  friend class ticket;
  std::array<std::size_t, static_cast<unsigned>(source::count)> references_{};
};

ticket::ticket(const ticket& other) : owner_(other.owner_), kind_(other.kind_) {
  if (owner_) {
    std::lock_guard guard(owner_->mutex_);
    ++owner_->references_[static_cast<unsigned>(kind_)];
  }
}

ticket::~ticket() {
  if (owner_) {
    std::lock_guard guard(owner_->mutex_);
    --owner_->references_[static_cast<unsigned>(kind_)];
  }
}

// 先析构载荷，再释放其代码凭证。禁用赋值以保留这个顺序。
template <class T> struct pinned {
  ticket code;
  T value;
  pinned(ticket guard, T item) : code(std::move(guard)), value(std::move(item)) {}
  pinned(const pinned&) = default;
  pinned(pinned&&) = default;
  pinned& operator=(pinned&&) = delete;
};

template <class T> auto keep(unload_gate& gate, source s, T value) {
  auto code = gate.acquire(s);
  check(code.has_value(), "初始化期间未取得代码凭证");
  return std::optional<pinned<T>>{std::in_place, std::move(*code), std::move(value)};
}

void run_users(unload_gate& gate, populate_fn populate, host_observation& seen,
               bool release_plan_first) {
  products items;
  check(populate && populate(items, seen), "插件初始化失败");
  auto storage = keep(gate, source::storage, std::move(items.storage));
  auto object = keep(gate, source::object, std::move(items.object));
  std::pmr::vector<std::byte> bytes{items.resource};
  bytes.resize(64);
  auto allocation = keep(gate, source::resource, std::move(bytes));
  auto registry = keep(gate, source::registry, std::move(items.generation));
  auto plans = keep(gate, source::plan, std::move(items.plans.value()));
  auto retained_plan = plans;
  auto event = keep(gate, source::event, std::move(items.event));
  auto task = keep(gate, source::task, std::move(items.task));

  caors::core::signal<void()> signal;
  auto connection = signal.connect([slot = std::move(*event)]() mutable { slot.value(); });
  event.reset();
  caors::execution::manual_executor queue{1, 0};
  caors::execution::work_item work{[job = std::move(*task)]() mutable noexcept { job.value(); }};
  task.reset();
  check(static_cast<bool>(queue.try_post(std::move(work))), "任务入队失败");

  auto expect = [&](unsigned pending) {
    check(gate.try_close() == gate.expected(pending) && seen.unloaded == 0, "卸载阻塞来源错误");
  };
  unsigned pending = all_sources;
  expect(pending);
  check(!gate.acquire(source::event) && !gate.acquire(source::task), "关闭后仍可接入工作");
  check(registry->value.resolve("p04.actor").find_property("health") && object->value->health == 42,
        "旧代类型描述或对象不可用");
  signal.emit();
  check(connection.disconnect() && seen.callbacks == 1, "事件回调未正常断开");
  expect(pending &= ~bit(source::event));
  storage.reset();
  check(seen.storage_destroyed == 1, "擦除载荷析构次数错误");
  expect(pending &= ~bit(source::storage));
  object.reset();
  check(seen.object_destroyed == 1, "对象析构次数错误");
  expect(pending &= ~bit(source::object));
  allocation.reset();
  check(seen.deallocated == 1, "插件 PMR 未回收内存");
  expect(pending &= ~bit(source::resource));

  {
    const auto root = registry->value.resolve("i32");
    registry.reset();
    expect(pending &= ~bit(source::registry));
    int input = 87;
    auto plan = plans->value.find(root);
    check(static_cast<bool>(plan), "旧代计划丢失");
    auto value = plan->capture(caors::meta::make_any_ref(root, input));
    check(value && *value == caors::core::value{std::int64_t{87}}, "旧代计划采集失败");
  }
  if (release_plan_first) {
    plans.reset();
    retained_plan.reset();
    expect(pending &= ~bit(source::plan));
  }
  std::fputs("检查在途任务\n", stderr);
  queue.close();
  std::jthread worker([&] { queue.poll(); });
  const bool entered = seen.entered.try_acquire_for(std::chrono::seconds{5});
  // 先保存观察结果，保证任何断言失败也不会遗留被闩锁阻塞的工作线程。
  const auto during_call = gate.try_close();
  seen.resume.release();
  worker.join();
  check(entered && during_call == gate.expected(pending) && seen.tasks == 1, "在途任务未被保护");
  if (!release_plan_first) {
    expect(bit(source::plan));
    plans.reset();
    expect(bit(source::plan));
    retained_plan.reset();
  }
  // 显式屏障路径的宿主将在本作用域退出后才声明静止。
}

// 竞争只发生在宿主准入层，落败的线程不会取得或调用任何插件符号。
void race_admission(const char* path) {
  for (unsigned i = 0; i < 32; ++i) {
    auto image = shared_library::open(path);
    check(static_cast<bool>(image), "竞争测试加载失败");
    unload_gate gate{*image, true};
    std::barrier start{2};
    std::latch attempted{1}, release{1};
    bool admitted{};
    std::jthread worker([&] {
      start.arrive_and_wait();
      auto hold = gate.acquire(source::event);
      admitted = hold.has_value();
      attempted.count_down();
      release.wait();
    });
    start.arrive_and_wait();
    const unsigned busy = gate.try_close();
    attempted.wait();
    const bool consistent =
        admitted ? busy == bit(source::event) && image->loaded() : busy == 0 && !image->loaded();
    release.count_down();
    worker.join();
    check(consistent && gate.try_close() == 0 && !image->loaded(), "准入与关闭竞争结果不一致");
  }
}

void measure_lease(unload_gate& gate) {
  constexpr unsigned iterations = 100000;
  auto original = gate.acquire(source::plan);
  check(original.has_value(), "基准准入失败");
  std::array<double, 5> times{};
  for (auto& ns : times) {
    const auto start = std::chrono::steady_clock::now();
    for (unsigned i = 0; i < iterations; ++i) {
      ticket copy{*original};
    }
    ns =
        std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() /
        iterations;
  }
  std::sort(times.begin(), times.end());
  std::printf("ticket_bytes=%zu copy_release_median_ns=%.2f\n", sizeof(ticket), times[2]);
}

void host_scope(const char* path, bool explicit_close) {
  host_observation seen;
  {
    auto image = shared_library::open(path);
    check(static_cast<bool>(image), "插件加载失败");
    {
      products session;
      auto populate = image->find_function<populate_fn>("populate");
      check(populate && populate(session, seen), "插件会话初始化失败");
      std::pmr::vector<std::byte> bytes{session.resource};
      bytes.resize(64);
      auto panel_plans = session.plans.value();
      const auto root = session.generation.resolve("i32");
      session.plans.reset();
      session.generation = {};
      auto plan = panel_plans.find(root);
      check(static_cast<bool>(plan), "面板未能保留旧计划");
      int input = 87;
      auto result = plan->capture(caors::meta::make_any_ref(root, input));
      check(result && *result == caors::core::value{std::int64_t{87}}, "面板计划采集失败");

      caors::core::signal<void()> signal;
      auto connection = signal.connect(std::move(session.event));
      caors::execution::manual_executor queue{1, 0};
      check(static_cast<bool>(queue.try_post(std::move(session.task))), "任务入队失败");
      signal.emit();
      queue.close();
      check(connection.disconnect(), "断开回调失败");
      signal.emit();
      std::jthread worker([&] { queue.poll(); });
      const bool entered = seen.entered.try_acquire_for(std::chrono::seconds{5});
      seen.resume.release();
      worker.join();
      check(entered && seen.callbacks == 1 && seen.tasks == 1, "宿主未排空回调与任务");
    }
    check(seen.storage_destroyed == 1 && seen.object_destroyed == 1 && seen.deallocated == 1 &&
              seen.unloaded == 0,
          "会话资源须在库仍加载时销毁");
    if (explicit_close)
      check(static_cast<bool>(image->close()), "显式关闭失败");
  }
  check(seen.unloaded == 1, "宿主作用域退出后未卸载插件");
}

void generation(const char* path, bool leased, bool release_plan_first) {
  host_observation seen;
  auto image = shared_library::open(path);
  check(static_cast<bool>(image), "插件加载失败");
  unload_gate gate{*image, leased};
  if (leased)
    measure_lease(gate);
  auto entry = image->find_function<populate_fn>("populate");
  std::fprintf(stderr, "加载完成，最后释放%s\n", release_plan_first ? "任务" : "计划");
  run_users(gate, entry, seen, release_plan_first);
  std::fputs("使用者已排空，关闭模块\n", stderr);
  gate.scope_finished();
  check(gate.try_close() == 0 && seen.unloaded == 1, "最后一个使用者退出后未卸载");
  check(gate.try_close() == 0 && seen.unloaded == 1 && !gate.acquire(source::plan),
        "重复关闭或重开准入");
}
} // namespace

int main(int argc, char** argv) {
  if (argc != 3)
    return 2;
  try {
    const std::string_view mode = argv[2];
    if (mode == "host_scope") {
      host_scope(argv[1], true);
      host_scope(argv[1], false);
      return 0;
    }
    if (mode != "lease" && mode != "barrier")
      return 2;
    const bool leased = mode == "lease";
    for (int round = 0; round < 2; ++round)
      generation(argv[1], leased, round == 1);
    if (leased)
      race_admission(argv[1]);
  } catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
}
