// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/serialization/reader.h>
#include <caors/serialization/writer.h>

#include <catch2/catch_all.hpp>

namespace caors::serialization {
class plan_set_builder;
}

namespace {
template <typename T> concept complete_type = requires { sizeof(T); };
static_assert(!complete_type<caors::serialization::plan_set_builder>,
              "逻辑读写接口不应引入冻结计划");
} // namespace

TEST_CASE("只包含读写接口即可生成和读取逻辑值", "[headers][serialization]") {
  namespace ser = caors::serialization;
  ser::value_writer output;
  REQUIRE_FALSE(output.events().write_i64(42));
  const auto value = output.finish();
  REQUIRE(value);
  ser::value_reader input{*value};
  auto number = input.root().get_if<std::int64_t>();
  REQUIRE(number);
  CHECK(*number == 42);
}
