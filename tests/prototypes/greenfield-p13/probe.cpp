// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "slot_map.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <optional>

namespace {
void check(bool value, const char* what) {
  if (!value) {
    std::fprintf(stderr, "P13: %s\n", what);
    std::exit(EXIT_FAILURE);
  }
}

void test_domains() {
  const auto host = p13::next_domain();
  const auto plugin = p13::plugin_domain();
  check(host != plugin && p13::next_domain() != plugin, "宿主与模块从同一处取号");
  using map = p13::slot_map<int>;
  map first, second;
  const auto a = first.emplace(1), b = second.emplace(2);
  check(a.slot_index == b.slot_index && a.generation == b.generation, "复现相同槽位与代数");
  check(!first.get(b) && !second.erase(a), "跨容器访问与擦除被拒绝");
  auto moved = std::move(first);
  check(!first.get(a) && moved.get(a) && *moved.get(a) == 1, "句柄随容器移动");
  // 模拟场景在同一地址上重建，域不能使用容器地址作为永久标识。
  std::optional<map> scene(std::in_place);
  auto old = scene->emplace(7);
  scene.emplace();
  auto fresh = scene->emplace(9);
  check(!scene->get(old) && scene->get(fresh), "同址重建不会复活旧句柄");

  map manual_a(std::pmr::get_default_resource(), 7), manual_b(std::pmr::get_default_resource(), 7);
  const auto duplicate = manual_a.emplace(1);
  manual_b.emplace(2);
  check(manual_b.get(duplicate) && *manual_b.get(duplicate) == 2, "显式编号冲突会命中另一对象");
  std::printf("handle_bytes=%zu\n", sizeof(map::handle));
}

void test_reuse() {
  p13::slot_map<int, std::uint8_t> map;
  auto first = map.emplace(10), second = map.emplace(20);
  check(map.erase(first) && !map.get(first) && *map.get(second) == 20, "移动末元素后反向索引有效");
  std::array<decltype(first), 255> history{};
  history[0] = first;
  for (unsigned generation = 2; generation <= 255; ++generation) {
    auto h = map.emplace(42);
    check(h.slot_index == first.slot_index && h.generation == generation, "槽位复用和代数递增");
    history[generation - 1] = h;
    check(map.erase(h), "擦除有效句柄");
  }
  const auto after = map.emplace(30);
  check(after.slot_index != first.slot_index, "耗尽的槽永久退休");
  for (auto h : history)
    check(!map.get(h), "历代句柄全部失效");
  map.clear();
  const auto current = map.emplace(99);
  check(!map.get(after) && !map.get(second) && *map.get(current) == 99, "clear 后旧句柄失效");
}

struct alignas(128) payload {
  explicit payload(int id) : value(id) {
    if (id < 0)
      throw id;
  }
  payload(payload&&) noexcept = default;
  payload& operator=(payload&&) noexcept = default;
  int value;
};
struct throwing_move {
  throwing_move(throwing_move&&) noexcept(false);
  throwing_move& operator=(throwing_move&&) noexcept(false);
};
template <class T>
concept accepted = requires { typename p13::slot_map<T>; };
static_assert(!accepted<throwing_move>);

class failing_resource final : public std::pmr::memory_resource {
public:
  int fail_at = -1, calls = 0, live = 0;

private:
  void* do_allocate(std::size_t n, std::size_t align) override {
    if (++calls == fail_at)
      throw std::bad_alloc{};
    auto* p = std::pmr::new_delete_resource()->allocate(n, align);
    ++live;
    return p;
  }
  void do_deallocate(void* p, std::size_t n, std::size_t align) noexcept override {
    --live;
    std::pmr::new_delete_resource()->deallocate(p, n, align);
  }
  bool do_is_equal(const memory_resource& other) const noexcept override { return this == &other; }
};

void test_failures() {
  for (int point : {1, 2}) {
    failing_resource resource;
    {
      p13::slot_map<payload> map(&resource);
      // 调试 STL 可在构造容器时分配迭代器代理，故障点从本次插入算起。
      resource.fail_at = resource.calls + point;
      try {
        (void)map.emplace(1);
        check(false, "首次插入应报告 OOM");
      } catch (const std::bad_alloc&) {
      }
      auto first = map.emplace(10);
      check(first.slot_index == 0 && first.generation == 1, "OOM 后未发布半成品槽");
      auto second = map.emplace(20);
      check(reinterpret_cast<std::uintptr_t>(map.get(second)) % alignof(payload) == 0,
            "过对齐载荷");
      check(map.erase(first), "制造可复用槽");
      try {
        (void)map.emplace(-1);
        check(false, "元素构造应失败");
      } catch (int) {
      }
      auto reused = map.emplace(11);
      check(reused.slot_index == first.slot_index && reused.generation == 2 && !map.get(first) &&
                map.get(second)->value == 20,
            "构造失败后空闲链与旧对象有效");
      resource.fail_at = resource.calls + 1;
      std::vector<decltype(first)> accepted_handles;
      try {
        for (;;) {
          accepted_handles.push_back(map.emplace(70));
        }
      } catch (const std::bad_alloc&) {
      }
      check(map.get(second) && map.get(second)->value == 20 && map.get(reused) &&
                map.get(reused)->value == 11,
            "扩容 OOM 保留旧句柄");
      for (auto h : accepted_handles)
        check(map.get(h) && map.get(h)->value == 70, "扩容前已接受的对象仍可访问");
      const auto retry = map.emplace(80);
      check(map.get(retry) && map.get(retry)->value == 80, "扩容失败后可重试");
    }
    check(resource.live == 0, "作用域结束后归还全部上游分配");
  }
}
} // namespace

int main() {
  test_domains();
  test_reuse();
  test_failures();
}
