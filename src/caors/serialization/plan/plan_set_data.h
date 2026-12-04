// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_PLAN_SET_DATA_H_
#define CAORS_SERIALIZATION_DETAIL_PLAN_SET_DATA_H_

#include "caors/meta/annotated_construction.h"
#include "caors/meta/cap/detail/keyed_ops.h"
#include "caors/meta/cap/enumeration/contract.h"
#include "caors/meta/cap/identity_reference/contract.h"
#include "caors/meta/cap/optional/contract.h"
#include "caors/meta/cap/owned_object.h"
#include "caors/meta/cap/representation.h"
#include "caors/meta/cap/sequence_identity/contract.h"
#include "caors/meta/cap/variant/contract.h"
#include "caors/meta/property_binding.h"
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
      issue.type_guid = native.guid();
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
  base::string name;
  meta::property_binding binding;
  std::size_t child;
  bool required;
  bool constructor_argument = false;
};

using scalar_reader = result<core::value, plan_error> (*)(const meta::cap::scalar_ops*,
                                                          const meta::any_ref&,
                                                          const execution_options&);

enum class plan_nullability { unknown, never_null, may_be_null };

struct plan_alternative {
  std::uint32_t id;
  std::size_t child;
};

struct plan_owned_candidate {
  base::guid tag;
  std::size_t child;
  const meta::cap::detail::owned_candidate* factory;
};

struct codec_dependency {
  std::size_t child;
  base::guid registered_guid;
};

struct plan_node {
  cap::codec_facade codec{};
  base::vector<codec_dependency> codec_children;
  std::optional<base::map<base::string, std::size_t, std::less<>>> codec_reference_fields;
  plan_operation codec_field_operations{};
  const meta::cap::owned_object_ops* owner = nullptr;
  base::vector<plan_owned_candidate> candidates;
  meta::cap::representation_facade representation;
  const meta::cap::capability_binding<meta::cap::enumeration>* enumeration = nullptr;
  const meta::cap::capability_binding<meta::cap::identity_reference>* reference = nullptr;
  base::type_id reference_target{};
  const meta::cap::variant_ops* variant = nullptr;
  base::vector<plan_alternative> alternatives;
  plan_nullability nullability = plan_nullability::unknown;
  const meta::cap::optional_ops* optional = nullptr;
  meta::type native;
  const core::storage_ops* storage = nullptr;
  const meta::native_type_ops* native_ops = nullptr;
  base::guid guid{};
  std::uint32_t record_version = 0;
  core::value_kind scalar_kind{};
  scalar_reader scalar = nullptr;
  const meta::cap::capability_binding<meta::cap::scalar>* scalar_binding = nullptr;
  const meta::cap::capability_binding<meta::cap::sequence>* sequence = nullptr;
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
  base::vector<plan_field> fields{};
  const meta::native_construction* construction{};
  base::vector<std::size_t> argument_fields{};
  base::vector<std::size_t> remaining_fields{};
};

// 优先就地恢复可写成员。只有构造入口的 Codec 需要可安装完整候选的字段位置。
inline bool constructs_for_field(const plan_node& child, const meta::property_binding& field) {
  if (child.representation)
    return field.can_set();
  if (!child.codec || !child.codec.can_construct() ||
      (field.can_borrow_mutable() && child.codec.can_restore_into()))
    return false;
  return field.can_set() || (field.can_borrow_mutable() && child.native_ops &&
                             (child.native_ops->move_assign || child.native_ops->copy_assign));
}

struct plan_set_data;
result<core::value, plan_error> capture_codec_child(const plan_set_data&, std::size_t index,
                                                    const void* source, std::size_t depth,
                                                    execution_options&);
result<core::value, plan_error> capture_codec(const plan_set_data&, std::size_t index,
                                              const meta::any_ref&, std::size_t depth,
                                              execution_options&);
result<void, plan_error> check_codec_input(reader_node, const execution_options&, std::size_t depth,
                                           std::size_t& remaining);

struct format_plan {
  data_schema schema;
  bool direct_io;
  static result<std::unique_ptr<reader>, plan_error> index(const plan&, field_reader&,
                                                           const execution_options&);
  static std::unique_ptr<reader> document(core::value value);
  static const format_plan& for_root(const plan& root);
};

struct plan_set_data {
  meta::registry_ref registry;
  base::map<std::size_t, format_plan> formats;
  base::vector<plan_node> nodes{};
  base::map<std::uint64_t, std::pair<std::size_t, plan_operation>> roots{};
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

#endif
