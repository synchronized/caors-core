// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/string_name.h"
#include "caors/meta/identity_id.h"

#include <cstdlib>
#include <string_view>

namespace {

constexpr std::string_view first = "caors.test.runtime.exit.original";
constexpr std::string_view second = "caors.test.runtime.exit.late";
std::string_view original_text;
std::uint64_t original_type{};
std::uint64_t original_capability{};

using caors::meta::identity_debug_domain;
using caors::meta::detail::get_or_create_identity_id;
using caors::meta::detail::identity_domain;

void check_at_exit() {
  const auto previous = caors::string_name::find(first);
  if (!previous || previous->view().data() != original_text.data() || previous->view() != first ||
      caors::meta::find_identity_debug_id(identity_debug_domain::type, first) != original_type ||
      caors::meta::find_identity_debug_name(identity_debug_domain::capability,
                                            original_capability) != first) {
    std::_Exit(EXIT_FAILURE);
  }
  const caors::string_name late_name{second};
  const auto type = get_or_create_identity_id(identity_domain::type, second.data(), second.size());
  const auto capability =
      get_or_create_identity_id(identity_domain::capability, second.data(), second.size());
  if (late_name.view() != second || !type || !capability || type == original_type ||
      capability == original_capability ||
      caors::meta::find_identity_debug_name(identity_debug_domain::type, type) != second ||
      caors::meta::find_identity_debug_id(identity_debug_domain::capability, second) !=
          capability) {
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
  original_type = get_or_create_identity_id(identity_domain::type, first.data(), first.size());
  original_capability =
      get_or_create_identity_id(identity_domain::capability, first.data(), first.size());
  return EXIT_SUCCESS;
}
