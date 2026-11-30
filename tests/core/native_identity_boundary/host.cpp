// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "identity.h"
#include "registry.h"

#include <catch2/catch_all.hpp>

#include <barrier>
#include <limits>
#include <thread>
#include <vector>

extern "C" std::uint64_t probe_a();
extern "C" std::uint64_t probe_b();

namespace {
using namespace identity_probe;
struct local {};
template <typename T>
concept identifiable = requires { type_id_of<T>(); };
static_assert(!identifiable<local>);
static_assert(!identifiable<local*>);
static_assert(!identifiable<decltype([] {})>);

class failing_resource final : public std::pmr::memory_resource {
public:
  std::size_t allocations{};
  std::size_t fail_at = std::numeric_limits<std::size_t>::max();

private:
  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    if (++allocations == fail_at)
      throw std::bad_alloc{};
    return std::pmr::new_delete_resource()->allocate(bytes, alignment);
  }
  void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override {
    std::pmr::new_delete_resource()->deallocate(ptr, bytes, alignment);
  }
  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }
};

TEST_CASE("P01 - failure at each registration allocation publishes neither key nor GUID") {
  const descriptor first{8, 8, 1, guid{1}};
  const descriptor candidate{8, 8, 1, guid{7}};
  const std::string key(192, 'k');
  failing_resource observed;
  registry reference(&observed);
  REQUIRE(reference.insert("first", first).id == 1);
  const auto baseline = observed.allocations;
  REQUIRE(reference.insert(key, candidate).id == 2);
  const auto steps = observed.allocations - baseline;
  REQUIRE(steps > 0);
  REQUIRE(reference.insert(key, candidate).id == 2);
  CHECK(observed.allocations == baseline + steps);

  for (std::size_t step = 1; step <= steps; ++step) {
    CAPTURE(step);
    failing_resource resource;
    registry table(&resource);
    REQUIRE(table.insert("first", first).id == 1);
    resource.fail_at = resource.allocations + step;
    REQUIRE_THROWS_AS(table.insert(key, candidate), std::bad_alloc);
    CHECK(table.insert("first", first).id == 1);
    REQUIRE(table.insert("replacement", candidate).id == 2);
    CHECK(table.insert(key, candidate).outcome == status::duplicate_guid);
    CHECK(table.insert(key, descriptor{8, 8, 1, {}}).id == 3);
  }
}

TEST_CASE("P01 - explicit identity agrees across host and two libraries") {
  std::array<std::uint64_t, 12> ids{};
  std::barrier start(static_cast<std::ptrdiff_t>(ids.size()));
  {
    std::vector<std::jthread> workers;
    for (std::size_t i = 0; i < ids.size(); ++i) {
      workers.emplace_back([&, i] {
        start.arrive_and_wait();
        switch (i % 3) {
        case 0:
          ids[i] = probe_a();
          break;
        case 1:
          ids[i] = probe_b();
          break;
        default:
          ids[i] = type_id_of<shared_value>().id;
        }
      });
    }
  }
  REQUIRE(ids.front() != 0);
  for (auto id : ids)
    CHECK(id == ids.front());
  const auto pointer = type_id_of<shared_value*>().id;
  REQUIRE(pointer != 0);
  CHECK(pointer != ids.front());
  CHECK(pointer == type_id_of<shared_value* const&>().id);
  CHECK(pointer != type_id_of<const shared_value*>().id);
  using pair = std::pair<shared_value, shared_value*>;
  using reverse = std::pair<shared_value*, shared_value>;
  const auto composed = type_id_of<pair>();
  REQUIRE(composed.outcome == status::ok);
  CHECK(composed.id != type_id_of<reverse>().id);
  CHECK(composed.id == type_id_of<const pair&>().id);
}

TEST_CASE("P01 - conflicting declarations leave the original identity intact") {
  const descriptor original{4, 4, 1, guid{9}};
  std::string key = "A4:test";
  const auto first = intern(key.data(), key.size(), original);
  REQUIRE(first.outcome == status::ok);
  key.clear();
  for (auto changed : {descriptor{8, 4, 1, guid{9}}, descriptor{4, 8, 1, guid{9}},
                       descriptor{4, 4, 2, guid{9}}, descriptor{4, 4, 1, guid{8}}}) {
    const auto rejected = intern("A4:test", 7, changed);
    CHECK(rejected.id == 0);
    CHECK(rejected.outcome == status::incompatible);
  }
  CHECK(intern("A5:other", 8, original).outcome == status::duplicate_guid);
  CHECK(intern("A4:test", 7, original).id == first.id);
  CHECK(intern(nullptr, 0, original).outcome == status::invalid);
}
} // namespace
