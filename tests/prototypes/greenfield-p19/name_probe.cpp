// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <array>
#include <cstdio>
#include <cstdlib>
#include <memory_resource>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#ifndef __EMSCRIPTEN__
#include <barrier>
#include <thread>
#endif

namespace {

void check(bool ok, const char* message) {
  if (!ok) {
    std::fprintf(stderr, "%s\n", message);
    std::abort();
  }
}

struct colliding_hash {
  using is_transparent = void;
  std::size_t operator()(std::string_view) const noexcept { return 0; }
};

class name_table {
public:
  name_table(std::size_t count, std::size_t bytes,
             std::pmr::memory_resource* storage = std::pmr::get_default_resource())
      : max_entries_(count), remaining_bytes_(bytes), names_(storage) {}

  // 空视图表示有效空名；nullopt 表示新名称超过预算。分配异常交由实验调用方观察。
  std::optional<std::string_view> intern(std::string_view text) {
    if (text.empty()) {
      return std::string_view{};
    }
    std::lock_guard lock(mutex_);
    if (const auto old = names_.find(text); old != names_.end()) {
      return *old;
    }
    if (names_.size() >= max_entries_ || text.size() > remaining_bytes_) {
      return std::nullopt;
    }
    const auto [entry, inserted] = names_.emplace(text);
    if (inserted) {
      remaining_bytes_ -= text.size();
    }
    return *entry;
  }

private:
  std::mutex mutex_;
  std::size_t max_entries_;
  std::size_t remaining_bytes_;
  std::pmr::unordered_set<std::pmr::string, colliding_hash, std::equal_to<>> names_;
};

class failing_resource final : public std::pmr::memory_resource {
public:
  std::optional<std::size_t> allocations_left;

private:
  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    if (allocations_left) {
      if (*allocations_left == 0) {
        throw std::bad_alloc{};
      }
      --*allocations_left;
    }
    return std::pmr::new_delete_resource()->allocate(bytes, alignment);
  }
  void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override {
    std::pmr::new_delete_resource()->deallocate(ptr, bytes, alignment);
  }
  bool do_is_equal(const std::pmr::memory_resource& rhs) const noexcept override {
    return this == &rhs;
  }
};

void check_budget_and_collision() {
  name_table table{3, 6};
  const auto a = table.intern({"x\0a", 3});
  check(a.has_value(), "首个名称未登记");
  check(!table.intern("long"), "超出字节预算");
  const auto b = table.intern({"x\0b", 3});
  check(b && a->data() != b->data() && *a != *b, "碰撞名称被合并");
  check(!table.intern("x"), "字节预算耗尽后仍接纳新名称");
  check(table.intern(*a)->data() == a->data(), "预算耗尽后未能复用已有名称");
  name_table empty_table{0, 0};
  check(empty_table.intern("").has_value() && !empty_table.intern("x"), "空名称消耗额度");
}

void check_allocation_failure() {
  const std::string long_name(128, 'x');
  bool saw_failure = false;
  for (std::size_t allowance = 0;; ++allowance) {
    failing_resource resource;
    name_table table{2, long_name.size() + 1, &resource};
    const auto old = table.intern("a").value();
    resource.allocations_left = allowance;
    try {
      if (table.intern(long_name)) {
        break;
      }
      check(false, "额度恰好够用时插入被拒绝");
    } catch (const std::bad_alloc&) {
      saw_failure = true;
      resource.allocations_left.reset();
      // 改用相同长度的另一名称，占满两项预算，检测误扣额度及半发布记录。
      const std::string replacement(long_name.size(), 'y');
      check(table.intern(replacement).has_value() && !table.intern(long_name), "失败未回滚");
      check(table.intern("a")->data() == old.data() && old == "a", "既有名称受影响");
    }
  }
  check(saw_failure, "未注入分配失败");
}

#ifndef __EMSCRIPTEN__
void check_concurrent_intern() {
  constexpr std::size_t workers = 8;
  constexpr std::size_t per_worker = 64;
  name_table table{1 + workers * per_worker + 1, 32768};
  std::barrier start{static_cast<std::ptrdiff_t>(workers)};
  std::array<const char*, workers> shared{};
  std::array<bool, workers> won{};
  std::vector<std::jthread> threads;
  for (std::size_t i = 0; i < workers; ++i) {
    threads.emplace_back([&, i] {
      start.arrive_and_wait();
      auto anchor = table.intern("shared").value();
      shared[i] = anchor.data();
      for (std::size_t j = 0; j < per_worker; ++j) {
        const auto key = std::to_string(i) + "/" + std::to_string(j);
        check(table.intern(key).has_value() && anchor == "shared", "扩容破坏名称视图");
      }
      start.arrive_and_wait();
      won[i] = table.intern("last/" + std::to_string(i)).has_value();
    });
  }
  threads.clear();
  std::size_t winners = 0;
  for (std::size_t i = 0; i < workers; ++i) {
    check(shared[i] == table.intern("shared")->data(), "并发登记产生不同地址");
    winners += won[i] ? 1U : 0U;
  }
  check(winners == 1, "最后一个名额须恰有一个成功者");
}

#endif

} // namespace

int main() {
  check_budget_and_collision();
  check_allocation_failure();
#ifndef __EMSCRIPTEN__
  check_concurrent_intern();
#endif
}
