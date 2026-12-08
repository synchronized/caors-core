// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../../../src/caors/identity/runtime/native_identity_table.h"
#include "../../failing_resource.h"
#include "identity.h"

#include "caors/meta/resolve.h"

#include <catch2/catch_all.hpp>

#include <array>
#include <barrier>
#include <thread>
#include <utility>
#include <vector>

extern "C" std::uint64_t probe_a(bool composite, const identity_probe::shared_keys&);
extern "C" std::uint64_t probe_b(bool composite, const identity_probe::shared_keys&);

namespace {
using namespace identity_probe;
struct local {};
using caors::type_id_of;
const shared_keys& host_keys() {
  static const shared_keys keys{caors::identity::declare_shared_type<shared_value>(),
                                caors::identity::declare_shared_type<composite_type>()};
  return keys;
}
using caors::tests::failing_resource;

TEST_CASE("身份表分配失败时同时撤回名称和编号") {
  const std::string key(192, 'k');
  failing_resource observed;
  caors::identity::detail::native_identity_table reference(&observed);
  REQUIRE(reference.intern("first") == 1);
  const auto baseline = observed.allocations;
  REQUIRE(reference.intern(key) == 2);
  const auto steps = observed.allocations - baseline;
  REQUIRE(steps > 0);
  REQUIRE(reference.intern(key) == 2);
  CHECK(observed.allocations == baseline + steps);

  for (std::size_t step = 1; step <= steps; ++step) {
    CAPTURE(step);
    failing_resource resource;
    caors::identity::detail::native_identity_table table(&resource);
    REQUIRE(table.intern("first") == 1);
    resource.fail_at = resource.allocations + step;
    REQUIRE_THROWS_AS(table.intern(key), std::bad_alloc);
    CHECK(table.intern("first") == 1);
    REQUIRE(table.intern("replacement") == 2);
    CHECK(table.intern(key) == 3);
  }
}

TEST_CASE("同一槽位首次查询与共享绑定只有一个结果") {
  using namespace caors::identity;
  detail::native_identity_table table{std::pmr::new_delete_resource()};
  detail::native_type_slot owner;
  const auto shared = table.acquire(owner, true);
  detail::native_type_slot second_owner;
  const auto competing = table.acquire(second_owner, true);
  REQUIRE(competing != shared);
  CHECK(table.bind(owner, competing) == type_binding::conflict);
  CHECK(table.acquire(owner, true) == shared);
  for (int round = 0; round < 32; ++round) {
    detail::native_type_slot slot;
    type_id queried;
    type_binding bound{};
    std::barrier start{2};
    {
      std::jthread worker{[&] {
        start.arrive_and_wait();
        queried = table.acquire(slot, false);
      }};
      start.arrive_and_wait();
      bound = table.bind(slot, shared);
    }
    REQUIRE(queried);
    if (queried == shared) {
      CHECK(bound == type_binding::added);
      CHECK(table.acquire(slot, true) == shared);
    } else {
      CHECK(bound == type_binding::conflict);
      CHECK_FALSE(table.acquire(slot, true));
    }
    CHECK(table.acquire(slot, false) == queried);
  }
}

TEST_CASE("宿主和两个动态库并发取得同一原生类型编号") {
  const auto& keys = host_keys();
  std::array<std::uint64_t, 12> ids{};
  std::barrier start(static_cast<std::ptrdiff_t>(ids.size()));
  {
    std::vector<std::jthread> workers;
    for (std::size_t i = 0; i < ids.size(); ++i) {
      workers.emplace_back([&, i] {
        start.arrive_and_wait();
        switch (i % 3) {
        case 0:
          ids[i] = probe_a(false, keys);
          break;
        case 1:
          ids[i] = probe_b(false, keys);
          break;
        default:
          ids[i] = type_id_of<shared_value>().value();
        }
      });
    }
  }
  REQUIRE(ids.front() != 0);
  for (auto id : ids)
    CHECK(id == ids.front());
  CHECK(caors::meta::resolve<shared_value>().id().value() == ids.front());
  CHECK(caors::type_id_of<const shared_value&>().value() == ids.front());
  CHECK_FALSE(caors::type_id_of<void>());
  const auto local_id = caors::type_id_of<local>();
  REQUIRE(local_id);
  CHECK(local_id == caors::type_id_of<const local&>());
  CHECK(local_id.value() != ids.front());
  const auto pointer = type_id_of<shared_value*>().value();
  REQUIRE(pointer != 0);
  CHECK(pointer != ids.front());
  CHECK(pointer == type_id_of<shared_value* const&>().value());
  CHECK(pointer != type_id_of<const shared_value*>().value());
  using pair = std::pair<shared_value, shared_value*>;
  using reverse = std::pair<shared_value*, shared_value>;
  const auto composed = type_id_of<pair>();
  REQUIRE(composed);
  CHECK(composed.value() != type_id_of<reverse>().value());
  CHECK(composed.value() == type_id_of<const pair&>().value());
}

TEST_CASE("P01 - 跨库组合身份保留模板实参和指针目标的限定符") {
  using key_value = std::pair<const shared_value, const volatile shared_value*>;
  const auto& keys = host_keys();
  const auto qualified = type_id_of<key_value>();
  REQUIRE(qualified);
  CHECK(probe_a(true, keys) == qualified.value());
  CHECK(probe_b(true, keys) == qualified.value());
  CHECK(type_id_of<const key_value&>().value() == qualified.value());
  const auto mutable_key = type_id_of<std::pair<shared_value, const volatile shared_value*>>();
  const auto immutable_pointer =
      type_id_of<std::pair<const shared_value, shared_value* const volatile>>();
  REQUIRE(mutable_key);
  REQUIRE(immutable_pointer);
  CHECK(mutable_key != qualified);
  CHECK(immutable_pointer != qualified);
}

} // namespace
