// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../../failing_resource.h"
#include "identity.h"
#include "registry.h"

#include <catch2/catch_all.hpp>

#include <barrier>
#include <thread>
#include <vector>

extern "C" std::uint64_t probe_a(bool composite);
extern "C" std::uint64_t probe_b(bool composite);

namespace {
using namespace identity_probe;
struct local {};
template <typename T>
concept identifiable = requires { type_id_of<T>(); };
static_assert(!identifiable<local>);
static_assert(!identifiable<local*>);
static_assert(!identifiable<decltype([] {})>);

using caors::tests::failing_resource;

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
          ids[i] = probe_a(false);
          break;
        case 1:
          ids[i] = probe_b(false);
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

TEST_CASE("P01 - 跨库组合身份保留模板实参和指针目标的限定符") {
  using key_value = std::pair<const shared_value, const volatile shared_value*>;
  const auto qualified = type_id_of<key_value>();
  REQUIRE(qualified.outcome == status::ok);
  REQUIRE(qualified.id != 0);
  CHECK(probe_a(true) == qualified.id);
  CHECK(probe_b(true) == qualified.id);
  CHECK(type_id_of<const key_value&>().id == qualified.id);
  const auto mutable_key = type_id_of<std::pair<shared_value, const volatile shared_value*>>();
  const auto immutable_pointer =
      type_id_of<std::pair<const shared_value, shared_value* const volatile>>();
  REQUIRE(mutable_key.outcome == status::ok);
  REQUIRE(immutable_pointer.outcome == status::ok);
  CHECK(mutable_key.id != qualified.id);
  CHECK(immutable_pointer.id != qualified.id);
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
