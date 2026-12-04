// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/string_name.h"
#include "caors/base/type_id_debug.h"
#include "caors/meta/cap/contract.h"

#include <cstdlib>
#include <string_view>

namespace {

constexpr std::string_view first = "caors.test.runtime.exit.original";
constexpr std::string_view second = "caors.test.runtime.exit.late";
std::string_view original_text;
struct original_contract {};
struct late_contract {};
caors::type_id original_id;
std::string_view original_type_name;

void check_at_exit() {
  const auto previous = caors::string_name::find(first);
  if (!previous || previous->view().data() != original_text.data() || previous->view() != first ||
      caors::base::find_identity_debug_id(original_type_name) != original_id ||
      caors::base::find_identity_debug_name(original_id) != original_type_name) {
    std::_Exit(EXIT_FAILURE);
  }
  const caors::string_name late_name{second};
  const auto late_id = caors::meta::cap::contract_id<late_contract>();
  const auto late_type_name = caors::base::find_identity_debug_name(late_id);
  if (late_name.view() != second || !late_id || late_id == original_id || late_type_name.empty() ||
      caors::base::find_identity_debug_id(late_type_name) != late_id) {
    std::_Exit(EXIT_FAILURE);
  }
}

} // namespace

int main() {
  // 先登记回调，静态链接的测试可在正常的逆序析构之后检查身份和名称。
  if (std::atexit(check_at_exit) != 0) {
    return EXIT_FAILURE;
  }
  const auto tag = caors::base::register_memory_tag("caors.string_name");
  const auto before = caors::base::statistics(tag);
  const auto empty = caors::string_name::find({});
  if (!empty || !empty->empty() || caors::string_name::find(first) ||
      caors::base::statistics(tag).allocation_count != before.allocation_count) {
    return EXIT_FAILURE;
  }
  original_text = caors::string_name::intern(first).view();
  original_id = caors::type_id_of<original_contract>();
  original_type_name = caors::base::find_identity_debug_name(original_id);
  if (original_type_name.empty())
    return EXIT_FAILURE;
  return EXIT_SUCCESS;
}
