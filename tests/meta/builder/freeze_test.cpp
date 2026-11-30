// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <catch2/catch_all.hpp>

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

struct property_record {
  std::string name;
  int revision{};
};

using candidate = std::vector<property_record>;

// 索引在候选追加记录后仍有效；代理不延长构建状态的寿命。
struct property_proxy {
  std::weak_ptr<candidate> state;
  std::size_t index;

  bool rename(std::string name) const {
    const auto record = state.lock();
    if (!record || index >= record->size())
      return false;
    (*record)[index].name = std::move(name);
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
  explicit generation(const candidate& state) : declarations_(state) {}

  static bool publish(std::shared_ptr<candidate>& state,
                      std::shared_ptr<const generation>& current) {
    if (!state)
      return false;
    // 在独立候选中完成布局和索引；任一步失败均保留旧代和可修正的构建状态。
    auto next = std::make_shared<generation>(*state);
    for (const auto& record : next->declarations_) {
      const effective_property entry{
          &record, {cast_base<host, intermediate>, cast_base<intermediate, declaring_base>}};
      if (!next->effective_.emplace(record.name, entry).second)
        return false;
    }
    current = std::move(next);
    state.reset();
    return true;
  }

  const effective_property* find(std::string_view name) const {
    const auto it = effective_.find(name);
    return it == effective_.end() ? nullptr : &it->second;
  }

private:
  generation(const generation&) = delete;
  generation& operator=(const generation&) = delete;

  const candidate declarations_;
  std::unordered_map<std::string_view, effective_property> effective_;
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
