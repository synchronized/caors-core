// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/canonical_type_name.h"
#include "caors/meta/detail/type_identity.h"

#include <catch2/catch_all.hpp>

#include <string>
#include <thread>
#include <vector>

namespace {

struct canonical_test_type {};

using function_type = int(double, const char*);
using member_pointer_type = int canonical_test_type::*;

constexpr std::string_view int_name = caors::base::detail::compiler_type_name<int>();
constexpr std::string_view const_int_ref_name =
    caors::base::detail::compiler_type_name<const int&>();
constexpr std::string_view test_type_name =
    caors::base::detail::compiler_type_name<canonical_test_type>();

static_assert(!int_name.empty());
static_assert(int_name == const_int_ref_name);
static_assert(int_name != test_type_name);

} // namespace

TEST_CASE("canonical type name normalizes top-level cv and reference", "[meta][type_identity]") {
  CHECK(caors::base::detail::compiler_type_name<int>() ==
        caors::base::detail::compiler_type_name<const int&>());
  CHECK(caors::base::detail::compiler_type_name<volatile int&&>() ==
        caors::base::detail::compiler_type_name<int>());
}

TEST_CASE("canonical type name distinguishes complete C++ types", "[meta][type_identity]") {
  CHECK(caors::base::detail::compiler_type_name<int*>() !=
        caors::base::detail::compiler_type_name<const int*>());
  CHECK(caors::base::detail::compiler_type_name<int[3]>() !=
        caors::base::detail::compiler_type_name<int[]>());
  CHECK(caors::base::detail::compiler_type_name<std::vector<int>>() !=
        caors::base::detail::compiler_type_name<std::vector<std::string>>());
  CHECK(caors::base::detail::compiler_type_name<function_type>() !=
        caors::base::detail::compiler_type_name<member_pointer_type>());
}
