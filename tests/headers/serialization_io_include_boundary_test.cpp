// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/serialization/reader.h>
#include <caors/serialization/writer.h>

#ifdef CAORS_SERIALIZATION_PLAN_SET_H_
#error "逻辑读写接口不应引入冻结计划"
#endif

#include <catch2/catch_all.hpp>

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
