// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/runtime/compiler_type_name.h"
#include "caors/identity/runtime/type_id.h"

#include <catch2/catch_all.hpp>

#include <string>
#include <vector>

namespace {

struct canonical_test_type {};

using function_type = int(double, const char*);
using member_pointer_type = int canonical_test_type::*;

using caors::identity::compiler_type_name;

static_assert(!compiler_type_name<int>().empty());
static_assert(compiler_type_name<int>() != compiler_type_name<const int>());
static_assert(compiler_type_name<int>() != compiler_type_name<int&>());
static_assert(compiler_type_name<const int&>() != compiler_type_name<const int&&>());
static_assert(compiler_type_name<int>() != compiler_type_name<canonical_test_type>());

} // namespace

TEST_CASE("原生编号忽略顶层 cv/ref", "[identity][type_id]") {
  CHECK(caors::type_id_of<int>() == caors::type_id_of<const int&>());
  CHECK(caors::type_id_of<int>() == caors::type_id_of<volatile int&&>());
}

TEST_CASE("编译器名称区分完整 C++ 类型", "[identity][type_id]") {
  CHECK(compiler_type_name<int*>() != compiler_type_name<const int*>());
  CHECK(compiler_type_name<int[3]>() != compiler_type_name<int[]>());
  CHECK(compiler_type_name<int[2][3]>() != compiler_type_name<int[2][4]>());
  CHECK(compiler_type_name<std::vector<int>>() != compiler_type_name<std::vector<std::string>>());
  CHECK(compiler_type_name<function_type>() != compiler_type_name<member_pointer_type>());
}
