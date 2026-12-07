// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/runtime/string_name.h"
#include "caors/identity/runtime/type_id.h"
#include "caors/memory/heap/memory_tag.h"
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

void check_at_exit() {
  const auto previous = caors::string_name::find(first);
  if (!previous || previous->view().data() != original_text.data() || previous->view() != first ||
      caors::type_id_of<const original_contract&>() != original_id) {
    std::_Exit(EXIT_FAILURE);
  }
  const caors::string_name late_name{second};
  const auto late_id = caors::meta::cap::contract_id<late_contract>();
  if (late_name.view() != second || !late_id || late_id == original_id ||
      late_id != caors::type_id_of<late_contract>()) {
    std::_Exit(EXIT_FAILURE);
  }
}

} // namespace

int main() {
  // 先登记回调，静态链接的测试可在正常的逆序析构之后检查身份和名称。
  if (std::atexit(check_at_exit) != 0) {
    return EXIT_FAILURE;
  }
  const auto tag = caors::memory::register_memory_tag("caors.string_name");
  const auto before = caors::memory::statistics(tag);
  const auto empty = caors::string_name::find({});
  if (!empty || !empty->empty() || caors::string_name::find(first) ||
      caors::memory::statistics(tag).allocation_count != before.allocation_count) {
    return EXIT_FAILURE;
  }
  original_text = caors::string_name::intern(first).view();
  original_id = caors::type_id_of<original_contract>();
  return original_id ? EXIT_SUCCESS : EXIT_FAILURE;
}
