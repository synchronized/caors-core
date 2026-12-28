// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/map.h"
#include "caors/meta/cap/detail/keyed_ops.h"
#include "caors/meta/cap/enumeration/contract.h"
#include "caors/meta/cap/identity_reference/contract.h"
#include "caors/meta/cap/optional/contract.h"
#include "caors/meta/cap/owned_object.h"
#include "caors/meta/cap/representation.h"
#include "caors/meta/cap/sequence_identity/contract.h"
#include "caors/meta/cap/variant/contract.h"
#include "caors/meta/construction.h"
#include "caors/meta/property.h"
#include "caors/serialization/plan_set.h"

#include <optional>

namespace caors::serialization {
class field_reader;
}

namespace caors::serialization::detail {

/** @brief 在边界补全诊断，保留更深节点已记录的原因、路径和类型。 */
struct diagnostic_context {
  meta::type native;
  plan_phase phase;

  unexpected<plan_error> fail(plan_error issue) const {
    if (!issue.native_type) {
      issue.native_type = native.id();
      issue.stable_id = native.stable_id();
    }
    if (!issue.phase)
      issue.phase = phase;
    return unexpected{std::move(issue)};
  }

  unexpected<plan_error> fail(error cause) const { return fail(plan_error{cause}); }

  template <typename T> result<T, plan_error> finish(result<T, plan_error> outcome) const {
    if (!outcome)
      return fail(std::move(outcome).error());
    return outcome;
  }
};

struct plan_field {
  caors::string name;
  meta::property property;
  meta::property_permissions access;
  std::size_t child;
  bool required;
  bool constructor_argument = false;
};

using scalar_reader = result<caors::value, plan_error> (*)(const meta::cap::scalar_ops*,
                                                           const meta::const_any_ref&,
                                                           const execution_options&);

enum class plan_nullability { unknown, never_null, may_be_null };

struct plan_alternative {
  std::uint32_t id;
  std::size_t child;
};

struct plan_owned_candidate {
  caors::stable_type_id tag;
  std::size_t child;
  const meta::cap::detail::owned_candidate* factory;
};

struct codec_dependency {
  std::size_t child;
  caors::stable_type_id registered_id;
};

struct plan_node {
  cap::codec_facade codec{};
  caors::vector<codec_dependency> codec_children;
  std::optional<caors::map<caors::string, std::size_t, std::less<>>> codec_reference_fields;
  plan_operation codec_field_operations{};
  const meta::cap::owned_object_ops* owner = nullptr;
  caors::vector<plan_owned_candidate> candidates;
  meta::cap::representation_facade representation;
  const meta::cap::binding<meta::cap::enumeration>* enumeration = nullptr;
  const meta::cap::binding<meta::cap::identity_reference>* reference = nullptr;
  caors::type_id reference_target{};
  schema_reference reference_declaration{};
  const meta::cap::variant_ops* variant = nullptr;
  caors::vector<plan_alternative> alternatives;
  plan_nullability nullability = plan_nullability::unknown;
  const meta::cap::optional_ops* optional = nullptr;
  meta::type native;
  const caors::storage_ops* storage = nullptr;
  const meta::native_type_ops* native_ops = nullptr;
  caors::guid variant_domain{};
  caors::stable_type_id record_id{};
  std::uint32_t record_version = 0;
  caors::value_kind scalar_kind{};
  scalar_reader scalar = nullptr;
  const meta::cap::binding<meta::cap::scalar>* scalar_binding = nullptr;
  const meta::cap::binding<meta::cap::sequence>* sequence = nullptr;
  const meta::cap::sequence_bulk_ops* sequence_bulk = nullptr;
  const meta::cap::sequence_identity_ops* sequence_identity = nullptr;
  meta::cap::sequence_identity_data::replace_fn replace_identified = nullptr;
  std::size_t element_node = 0;
  const meta::cap::detail::keyed_container_ops* keyed = nullptr;
  const meta::cap::detail::keyed_bulk_ops* keyed_bulk = nullptr;
  std::size_t key_node = 0;
  std::optional<std::size_t> mapped_node;
  bool supports_config() const noexcept {
    return !codec && !owner && !variant && !keyed && !sequence_identity;
  }
  bool is_scalar() const noexcept { return scalar_binding || scalar; }
  bool complete_value() const noexcept {
    return (codec && codec.can_construct()) || owner || is_scalar() || enumeration || sequence ||
           keyed || optional || variant || reference || representation;
  }
  caors::vector<plan_field> fields{};
  std::optional<meta::construction> construction;
  caors::vector<std::size_t> argument_fields{};
  caors::vector<std::size_t> remaining_fields{};
};

// 优先就地恢复可写成员。只有构造入口的 Codec 需要可安装完整候选的字段位置。
inline bool constructs_for_field(const plan_node& child, const meta::property_permissions& access) {
  if (child.representation)
    return access.has_setter;
  if (!child.codec || !child.codec.can_construct() ||
      ((!access.has_setter && access.borrow) && child.codec.can_restore_into()))
    return false;
  return access.move_write || access.copy_write;
}

struct plan_set_data;
result<caors::value, plan_error> capture_codec_child(const plan_set_data&, std::size_t index,
                                                     const void* source, std::size_t depth,
                                                     execution_options&);
result<caors::value, plan_error> capture_codec(const plan_set_data&, std::size_t index,
                                               const meta::const_any_ref&, std::size_t depth,
                                               execution_options&);
result<void, plan_error> check_codec_input(reader_node, const execution_options&, std::size_t depth,
                                           std::size_t& remaining);

struct format_plan {
  data_schema schema;
  bool direct_io;
  static result<std::unique_ptr<reader>, plan_error> index(const plan&, field_reader&,
                                                           const execution_options&);
  static std::unique_ptr<reader> document(caors::value value);
  static const format_plan& for_root(const plan& root);
};

struct plan_set_data {
  meta::registry_ref registry;
  caors::map<std::size_t, format_plan> formats;
  caors::vector<plan_node> nodes{};
  caors::map<std::uint64_t, std::pair<std::size_t, plan_operation>> roots{};
};

inline std::optional<std::size_t> codec_child(const plan_set_data& data, const plan_node& node,
                                              type_id id) {
  for (const auto& dep : node.codec_children)
    if (data.nodes[dep.child].native.id() == id)
      return dep.child;
  return {};
}

result<format_plan, schema_error> compile_format(const plan_set_data& data, std::size_t index);
inline const format_plan& format_plan::for_root(const plan& root) {
  return root.data_->formats.at(root.index_);
}
inline value_format_limits format_limits(const execution_options& options) {
  return {.max_bytes = options.max_bytes,
          .max_nodes = options.max_nodes,
          .max_depth = options.max_depth,
          .max_container_items = options.max_container_items,
          .max_string_bytes = options.max_string_bytes,
          .max_binary_bytes = options.max_binary_bytes,
          .ignore_unknown_fields = options.ignore_unknown_fields};
}

unexpected<plan_error> at_entry(plan_error reason, std::size_t index, bool key);
unexpected<plan_error> at_index(plan_error reason, std::size_t index);

result<void, plan_error> qualify_operations(const plan_set_data& plans, std::size_t index,
                                            plan_operation requested);
} // namespace caors::serialization::detail
