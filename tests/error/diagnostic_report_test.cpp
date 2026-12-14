// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/config.h"
#include "caors/base/result.h"
#include "caors/core/diagnostic_report.h"

#include <catch2/catch_all.hpp>

#include <string>

namespace {
using caors::diagnostic_report;

struct provider final : std::error_category {
  const char* name() const noexcept override { return "demo"; }
  std::string message(int value) const override {
#if CAORS_HAS_EXCEPTIONS
    if (value == 42)
      throw std::bad_alloc{};
#endif
    return std::to_string(value);
  }
};

TEST_CASE("诊断报告拥有分类与消息，复制后不借用原对象", "[error]") {
  diagnostic_report saved;
  {
    provider first, second;
    caors::error a{std::error_code{7, first}}, b{std::error_code{7, second}};
    CHECK(a != b);
    diagnostic_report original;
    auto root = original.append(a);
    REQUIRE(root == 0);
    std::string text{"detail"};
    REQUIRE(original.append_message(b, text, root) == 1);
    text.clear();
    saved = original;
  }
  CHECK_FALSE(saved.incomplete());
  CHECK(saved.at(0)->category == "demo");
  CHECK(saved.at(0)->message == "7");
  CHECK_FALSE(saved.at(0)->parent);
  CHECK(saved.at(1)->message == "detail");
  CHECK(saved.at(1)->parent == 0);
  CHECK_FALSE(saved.at(2));
  caors::result<int, diagnostic_report> failure{caors::unexpected{saved}};
  REQUIRE(failure.failed());
  CHECK(failure.error().at(1)->value == 7);
}

TEST_CASE("诊断文本不足时保留完整码点和后续原因的数值", "[error]") {
  provider domain;
  diagnostic_report report;
  const auto prefix = std::string(diagnostic_report::text_capacity - 6, 'a');
  REQUIRE(report.append_message(std::error_code{1, domain}, prefix + "界"));
  CHECK(report.truncated());
  CHECK(report.incomplete());
  CHECK(report.at(0)->message == prefix);
  REQUIRE(report.append(std::error_code{2, domain}, 0));
  CHECK(report.at(1)->value == 2);
  CHECK(report.at(1)->parent == 0);
  CHECK(report.at(1)->message.empty());
}

TEST_CASE("诊断拒绝非法父索引和损坏的 UTF-8，原因链有上限", "[error]") {
  diagnostic_report report;
  CHECK_FALSE(report.append(caors::errc::pending, 0));
  CHECK(report.size() == 0);
  REQUIRE(report.append_message(caors::errc::pending, "\xed\xa0\x80"));
  CHECK(report.at(0)->message.empty());
  CHECK(report.incomplete());
  CHECK_FALSE(report.truncated());
  for (std::size_t i = 1; i < diagnostic_report::entry_capacity; ++i)
    REQUIRE(report.append_message(caors::errc::pending, "cause", i - 1) == i);
  CHECK_FALSE(report.append(caors::errc::pending));
  CHECK(report.truncated());
  CHECK(report.size() == diagnostic_report::entry_capacity);
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("分类格式化分配失败仍保留原错误和原因链", "[error]") {
  provider domain;
  const caors::error original{std::error_code{42, domain}};
  diagnostic_report report;
  REQUIRE(report.append(original) == 0);
  REQUIRE(report.append(original, 0) == 1);
  CHECK(report.incomplete());
  CHECK_FALSE(report.truncated());
  CHECK(report.at(1)->parent == 0);
  CHECK(report.at(1)->message.empty());
  CHECK(report.at(1)->value == 42);
  CHECK(report.at(0)->category == "demo");
  CHECK(original.code() == std::error_code{42, domain});
}
#endif
} // namespace
