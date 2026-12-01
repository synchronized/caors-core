// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/capability_facade.h"
#include "caors/meta/error.h"
#include "caors/meta/value/any.h"
#include "object_test_common.h"

using namespace caors::tests::object;

TEST_CASE("对象的继承与构造通过显式反射注册", "[object]") {
  caors::meta::registry registry;
  caors::meta::context context{registry};
  REQUIRE_FALSE(
      caors::registration::type_<caors::object>(context, caors::object::static_type_name())
          .commit());
  REQUIRE_FALSE(
      caors::registration::type_<relation_actor>(context, relation_actor::object_type_name)
          .parent<caors::object>()
          .commit());
  REQUIRE_FALSE(
      caors::registration::type_<relation_player>(context, relation_player::object_type_name)
          .parent<relation_actor>()
          .meta()
          .factory()
          .commit());
  const auto type = registry.find_type(relation_player::object_type_name);
  REQUIRE(type.is_object());
  REQUIRE(registry.is_a(type.id(), relation_actor::static_type_id()));
  caors::tracking_resource resource{&caors::get_system_memory_resource()};
  {
    auto owner = type.get_capability<caors::meta::factory_capability>().construct(&resource);
    REQUIRE(owner);
    auto* base = static_cast<caors::object*>(
        registry.upcast(type.id(), caors::object::static_type_id(), owner.mutable_data()));
    REQUIRE(base != nullptr);
    CHECK(base->type_id() == relation_player::static_type_id());
    CHECK(resource.statistics().bytes_in_use > 0);
  }
  CHECK(resource.statistics().bytes_in_use == 0);
}

TEST_CASE("对象声明的持久 GUID 在普通注册中保持唯一", "[object]") {
  caors::meta::registry registry;
  caors::meta::context context{registry};
  REQUIRE_FALSE(
      caors::registration::type_<guid_owner_actor>(context, guid_owner_actor::object_type_name)
          .commit());
  CHECK(caors::registration::type_<duplicate_guid_player>(context,
                                                          duplicate_guid_player::object_type_name)
            .commit() == caors::meta::registration_errc::duplicate_guid);
  CHECK(registry.find_type(guid_owner_actor::static_type_guid).id() ==
        guid_owner_actor::static_type_id());
}
