// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "serialization_test_support.h"

#include <string>
#include <string_view>

namespace caors::tests::serialization::object_ptr_graph {

struct object_ptr_graph_actor {
  caors::object_ptr<object_ptr_target> primary{};
  caors::object_ptr<object_ptr_target> secondary{};
  caors::vector<caors::object_ptr<object_ptr_target>> related{};
};

inline void require_object_ptr_graph_metadata() {
  REQUIRE(registration_result_ok(caors::registration::type_<object_ptr_graph_actor>(
                                     "caors.test.serialization.object_ptr_graph_actor")
                                     .meta()
                                     .property("primary", &object_ptr_graph_actor::primary)
                                     .property("secondary", &object_ptr_graph_actor::secondary)
                                     .property("related", &object_ptr_graph_actor::related)
                                     .serialization()
                                     .commit()));
}

} // namespace caors::tests::serialization::object_ptr_graph
