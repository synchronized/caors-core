// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "object_test_common.h"

using namespace caors::tests::object;

TEST_CASE("object - typed base exposes runtime type information", "[object]") {
  runtime_player instance;
  caors::object& base = instance;

  CHECK(runtime_player::static_type_id());
  CHECK(runtime_player::static_type_id() == caors::meta::id_of<runtime_player>());
  CHECK(base.type_id() == runtime_player::static_type_id());
  CHECK(base.type_name() == runtime_player::object_type_name);
}
