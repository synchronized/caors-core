# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

caors_add_example(caors_example_serialization_polymorphic_value polymorphic_value.cpp)

add_subdirectory(scene)
set_property(GLOBAL APPEND PROPERTY CAORS_EXAMPLE_TARGETS caors_scene_host)
