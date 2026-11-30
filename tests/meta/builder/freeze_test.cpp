// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../../failing_resource.h"
#include "caors/config.h"

#include <catch2/catch_all.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <memory_resource>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if CAORS_HAS_BACKGROUND_THREADS
#include <latch>
#include <thread>
#endif

namespace {

struct property_record {
  using allocator_type = std::pmr::polymorphic_allocator<char>;

  property_record(std::string_view text, int version) : name(text), revision(version) {}
  property_record(const property_record& source, allocator_type allocator)
      : name(source.name, allocator), revision(source.revision) {}

  std::pmr::string name;
  int revision{};
};

using candidate = std::vector<property_record>;

// 索引在候选追加记录后仍有效；代理不延长构建状态的寿命。
struct property_proxy {
  std::weak_ptr<candidate> state;
  std::size_t index;

  bool rename(std::string_view name) const {
    const auto record = state.lock();
    if (!record || index >= record->size())
      return false;
    (*record)[index].name = name;
    return true;
  }
};

struct left_base {
  int guard{};
};
struct declaring_base {
  int field{};
};
struct intermediate : left_base, declaring_base {};
struct prefix_base {
  int prefix{};
};
struct host : prefix_base, intermediate {};

using cast_step = const void* (*)(const void*) noexcept;

template <class Derived, class Base> const void* cast_base(const void* ptr) noexcept {
  return static_cast<const Base*>(static_cast<const Derived*>(ptr));
}

struct effective_property {
  const property_record* declaration;
  std::array<cast_step, 2> path;

  const declaring_base* owner(const host& instance) const noexcept {
    const void* object = &instance;
    for (auto step : path)
      object = step(object);
    return static_cast<const declaring_base*>(object);
  }
};

class generation {
public:
  generation(const candidate& state, std::pmr::memory_resource* resource)
      : declarations_(state.begin(), state.end(), resource), effective_(state.size(), resource) {
    // 冻结后只读，排序索引直接定长构造；调试 STL 在部分空容器的 noexcept 构造内会分配代理。
    for (std::size_t i = 0; i < declarations_.size(); ++i)
      effective_[i] = {&declarations_[i],
                       {cast_base<host, intermediate>, cast_base<intermediate, declaring_base>}};
    std::ranges::sort(effective_, {}, name_of);
  }

  static bool publish(std::shared_ptr<candidate>& state, std::shared_ptr<const generation>& current,
                      std::pmr::memory_resource* resource = std::pmr::new_delete_resource()) {
    if (!state)
      return false;
    // 在独立候选中完成布局和索引；任一步失败均保留旧代和可修正的构建状态。
    auto next = std::allocate_shared<generation>(
        std::pmr::polymorphic_allocator<generation>{resource}, *state, resource);
    if (std::ranges::adjacent_find(next->effective_, {}, name_of) != next->effective_.end())
      return false;
    current = std::move(next);
    state.reset();
    return true;
  }

  const effective_property* find(std::string_view name) const {
    const auto it = std::ranges::lower_bound(effective_, name, {}, name_of);
    return it != effective_.end() && name_of(*it) == name ? &*it : nullptr;
  }

private:
  generation(const generation&) = delete;
  generation& operator=(const generation&) = delete;

  static std::string_view name_of(const effective_property& item) noexcept {
    return item.declaration->name;
  }

  const std::pmr::vector<property_record> declarations_;
  std::pmr::vector<effective_property> effective_;
};

} // namespace

TEST_CASE("meta prototype - freeze keeps indexed records and inherited access across generations",
          "[meta][foundation]") {
  auto state = std::make_shared<candidate>();
  state->push_back({"initial", 1});
  const property_proxy first{state, 0};
  const auto capacity = state->capacity();
  for (std::size_t i = 0; i < capacity; ++i)
    state->push_back({std::to_string(i), 0});
  REQUIRE(state->capacity() > capacity);
  REQUIRE(first.rename("field"));

  std::shared_ptr<const generation> current;
  REQUIRE(generation::publish(state, current));
  CHECK_FALSE(first.rename("expired"));
  const auto previous = current;
  const auto* original = previous->find("field");
  REQUIRE(original);
  const auto* declaration = original->declaration;
  REQUIRE(declaration->revision == 1);

  host instance{};
  instance.field = 37;
  const declaring_base* expected = &instance;
  REQUIRE(static_cast<const void*>(expected) != static_cast<const void*>(&instance));
  CHECK(original->owner(instance) == expected);
  CHECK(original->owner(instance)->field == 37);

  state = std::make_shared<candidate>(candidate{{"field", 2}, {"field", 3}});
  const property_proxy second{state, 1};
  CHECK_FALSE(generation::publish(state, current));
  CHECK(current == previous);
  REQUIRE(second.rename("another"));
  REQUIRE(generation::publish(state, current));
  CHECK_FALSE(second.rename("expired"));
  REQUIRE(current != previous);
  REQUIRE(current->find("field"));
  CHECK(current->find("field")->declaration->revision == 2);
  REQUIRE(current->find("another"));
  CHECK(previous->find("another") == nullptr);
  CHECK(previous->find("field") == original);
  CHECK(original->declaration == declaration);
  CHECK(declaration->revision == 1);
  CHECK(original->owner(instance) == expected);
}

TEST_CASE("meta prototype - every failed freeze allocation preserves the published generation",
          "[meta][foundation]") {
  auto initial = std::make_shared<candidate>(candidate{{"old", 1}});
  std::shared_ptr<const generation> previous;
  REQUIRE(generation::publish(initial, previous));
  const std::string long_name(192, 'x');
  const candidate input{{long_name, 2}, {"second", 3}};
  caors::tests::failing_resource observed;
  {
    auto state = std::make_shared<candidate>(input);
    auto current = previous;
    REQUIRE(generation::publish(state, current, &observed));
    REQUIRE(current->find(long_name));
  }
  REQUIRE(observed.allocations > 0);
  REQUIRE(observed.bytes_in_use == 0);
  for (std::size_t step = 1; step <= observed.allocations; ++step) {
    CAPTURE(step);
    caors::tests::failing_resource resource;
    resource.fail_at = step;
    auto state = std::make_shared<candidate>(input);
    const property_proxy proxy{state, 0};
    auto current = previous;
    REQUIRE_THROWS_AS(generation::publish(state, current, &resource), std::bad_alloc);
    CHECK(current == previous);
    CHECK(current->find("old"));
    CHECK_FALSE(current->find(long_name));
    CHECK(resource.bytes_in_use == 0);
    REQUIRE(proxy.rename("retry"));
    REQUIRE(generation::publish(state, current, &resource));
    REQUIRE(current->find("retry"));
    CHECK(current->find("retry")->declaration->revision == 2);
    CHECK_FALSE(proxy.rename("expired"));
    current.reset();
    CHECK(resource.bytes_in_use == 0);
  }
}

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("meta prototype - concurrent readers retain their generation across publication",
          "[meta][foundation]") {
  std::shared_ptr<const generation> current;
  auto state = std::make_shared<candidate>(candidate{{"field", 1}});
  REQUIRE(generation::publish(state, current));
  const std::weak_ptr<const generation> previous = current;
  std::array<bool, 2> valid{};
  std::latch ready{static_cast<std::ptrdiff_t>(valid.size())};
  {
    std::array<std::jthread, 2> readers;
    for (std::size_t i = 0; i < readers.size(); ++i) {
      readers[i] = std::jthread([snapshot = current, &ready, &valid, i](std::stop_token stop) {
        const auto* original = snapshot->find("field");
        const auto still_valid = [&] {
          return original && original == snapshot->find("field") &&
                 original->declaration->revision == 1 && !snapshot->find("new");
        };
        ready.count_down();
        bool ok = true;
        while (!stop.stop_requested() && ok) {
          ok = still_valid();
          std::this_thread::yield();
        }
        valid[i] = ok && still_valid();
      });
    }
    ready.wait();
    state = std::make_shared<candidate>(candidate{{"field", 2}, {"new", 3}});
    REQUIRE(generation::publish(state, current));
    REQUIRE(current->find("new"));
    REQUIRE(current->find("field"));
    CHECK(current->find("field")->declaration->revision == 2);
    CHECK_FALSE(previous.expired());
  }
  CHECK(valid[0]);
  CHECK(valid[1]);
  CHECK(previous.expired());
}
#endif
