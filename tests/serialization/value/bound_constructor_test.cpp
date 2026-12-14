// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_builder.h"
#include "caors/serialization/plan_set.h"
#include <catch2/catch_all.hpp>

namespace {
using namespace caors;
using namespace caors::serialization;

struct token {
  static inline int live = 0;
  explicit token(int input) : number(input) { ++live; }
  token(token&& other) noexcept : number(other.number) { ++live; }
  token(const token&) = delete;
  ~token() { --live; }
  const int number;
};

struct document {
  document(token item, containers::string&& name, const int& format_version)
      : id(std::move(item)), title(std::move(name)), version(format_version) {}
  document(const document&) = delete;
  document(document&&) = delete;
  const token id;
  const containers::string title;
  const int version;
  bool enabled = true;
};

constexpr guid token_id = guid::literal("b40208a1-e3a1-457e-8f19-fdded2a3c56a");
constexpr guid doc_id = guid::literal("b40208a1-e3a1-457e-8f19-fdded2a3c56b");

caors::value record_value(guid id, std::initializer_list<caors::record_field> fields) {
  return caors::value::record(id, {fields.begin(), fields.size()}).value();
}

meta::registry_ref types_for_documents() {
  meta::registry_builder types;
  REQUIRE(types.type<token>(token_id)
                    .metadata(record{record_policy::all})
                    .property<&token::number>("number")
                    .constructor<int>()(constructor_binding{"number"})
                    .commit().ok());
  REQUIRE(types.type<document>(doc_id)
                    .metadata(record{record_policy::all})
                    .property<&document::id>("token")(field{"id"})
                    .property<&document::title>("title")
                    .property<&document::version>("version")
                    .property<&document::enabled>("enabled")
                    .constructor<token, containers::string&&, const int&>()(
                        constructor_binding{"id", "title", "version"})
                    .commit().ok());
  return types.build().value();
}

TEST_CASE("按精确参数顺序构造不可移动的根并恢复剩余字段", "[serialization]") {
  const auto registry = types_for_documents();
  plan_set_builder builder{registry};
  const auto type = registry.resolve<document>();
  REQUIRE(builder.add_root(type, plan_operation::capture | plan_operation::construct).ok());
  const auto plans = builder.build().value();
  const auto root = plans.find(type).value();
  const auto text = "a long name that requires independent storage after construction";
  const auto saved =
      record_value(doc_id, {{"enabled", caors::value{false}},
                            {"id", record_value(token_id, {{"number", caors::value{37}}})},
                            {"title", caors::value::text(text).value()},
                            {"version", caors::value{9}}});
  std::pmr::unsynchronized_pool_resource output;
  meta::any native;
  const int before = token::live;
  {
    std::pmr::monotonic_buffer_resource scratch;
    auto result = root.construct(saved, {.scratch_resource = &scratch, .result_resource = &output});
    REQUIRE(result);
    native = std::move(*result);
  }
  const auto* doc = native.try_cast<const document>();
  REQUIRE(doc);
  CHECK(doc->id.number == 37);
  CHECK(doc->title == text);
  CHECK(doc->title.get_allocator().resource() == &output);
  CHECK(doc->version == 9);
  CHECK_FALSE(doc->enabled);
  CHECK(root.capture(native.borrow()).value() == saved);
  CHECK(token::live == before + 1);
  native.reset();
  CHECK(token::live == before);

  REQUIRE(builder.add_root(type, plan_operation::restore_into).ok());
  CHECK_FALSE(builder.build());
}

TEST_CASE("构造绑定字段必须存在，执行前定位嵌套缺失字段", "[serialization]") {
  const auto registry = types_for_documents();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<document>(plan_operation::construct).ok());
  const auto plans = builder.build().value();
  const auto root = plans.find(registry.resolve<document>()).value();
  auto missing = record_value(doc_id, {{"id", record_value(token_id, {})},
                                       {"title", caors::value::text("name").value()},
                                       {"version", caors::value{4}}});
  const auto before = token::live;
  auto result = root.construct(missing);
  REQUIRE_FALSE(result);
  CHECK(result.error().path == containers::vector<containers::string>{"id", "number"});
  CHECK(token::live == before);
}
} // namespace
