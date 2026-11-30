// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/object/registration.h"
#include "serialization_test_support.h"

#include <string>
#include <string_view>

namespace caors::tests::serialization::object_ptr_manager {

inline void require_object_ptr_actor_metadata() {
  const caors::error object_status =
      caors::objects::object_type<object_ptr_target>("caors.test.serialization.object_ptr_target")
          .commit();
  REQUIRE((object_status == caors::error{} || object_status.value() == caors::errc::duplicate_id));
  require_serializable_property_type<object_ptr_actor>("caors.test.serialization.object_ptr_actor",
                                                       "target", &object_ptr_actor::target);
}

} // namespace caors::tests::serialization::object_ptr_manager
