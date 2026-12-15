// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/registration/extension_builder.h"

namespace caors::meta::detail {

class registry_state;

// 仅构建期间存活。未提交即逆序归还载荷，并撤销隐式登记。
class extension_transaction final {
public:
  explicit extension_transaction(registry_state& target) : state(target) {}
  extension_transaction(const extension_transaction&) = delete;
  extension_transaction& operator=(const extension_transaction&) = delete;
  ~extension_transaction();
  [[nodiscard]] build_diagnostic apply(extension_queue& extensions);
  void commit() noexcept { batches.clear(); }

private:
  struct applied_batch {
    detail::extension_batch& batch;
    detail::type_record* record{};
    std::size_t applied{};
    bool created{};
  };

  registry_state& state;
  caors::vector<applied_batch> batches;
  std::optional<std::size_t> previous_source(const type_record&, const build_diagnostic&) const;
};

} // namespace caors::meta::detail
