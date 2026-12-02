// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "helpers.h"

namespace caors::serialization::detail {

[[nodiscard]] value_result
make_sequence_value(const meta::cap::sequence_view<meta::cap::access::read_only>& view,
                    const serialization::context& context) {
  const auto size = view.size();

  vector<core::sequence_element> elements;
  elements.reserve(size);
  for (std::size_t index = 0; index < size; ++index) {
    any temporary;
    any_ref element = sequence_element_for_read(view, index, temporary, context);
    if (!element.valid()) {
      return caors::unexpected{caors::error{errc::unsupported}};
    }

    serialization::context nested_context{};
    if (const error status = context.enter_nested_value(nested_context); status) {
      return caors::unexpected{status};
    }

    value_result encoded = make_serialized_value(element, nested_context);
    if (encoded.failed()) {
      return encoded;
    }

    elements.push_back({{}, *std::move(encoded)});
  }

  return core::value::sequence(core::sequence_mode::positional, elements);
}

[[nodiscard]] value_result
make_set_value(const meta::cap::set_view<meta::cap::access::read_only>& view,
               const serialization::context& context) {
  const auto size = view.size();
  vector<core::sequence_element> elements;
  elements.reserve(size);
  auto status = visit_keyed_entries(view, size, [&](std::size_t, const any_ref& element) -> error {
    serialization::context nested_context{};
    if (const error nested = context.enter_nested_value(nested_context); nested) {
      return nested;
    }

    value_result encoded = make_serialized_value(element, nested_context);
    if (encoded.failed()) {
      return encoded.error();
    }

    elements.push_back({{}, *std::move(encoded)});
    return {};
  });
  if (status)
    return caors::unexpected{status};
  return core::value::sequence(core::sequence_mode::positional, elements);
}

[[nodiscard]] value_result
make_associative_value(const meta::cap::associative_view<meta::cap::access::read_only>& view,
                       const serialization::context& context) {
  const auto size = view.size();
  vector<core::map_entry> entries;
  entries.reserve(size);
  auto status = visit_keyed_entries(
      view, size, [&](std::size_t, const any_ref& key, const any_ref& value) -> error {
        serialization::context nested_context{};
        if (const error nested = context.enter_nested_value(nested_context); nested) {
          return nested;
        }

        value_result encoded_key = make_serialized_value(key, nested_context);
        if (encoded_key.failed()) {
          return encoded_key.error();
        }

        value_result encoded_value = make_serialized_value(value, nested_context);
        if (encoded_value.failed()) {
          return encoded_value.error();
        }

        entries.push_back(core::map_entry{*std::move(encoded_key), *std::move(encoded_value)});
        return {};
      });
  if (status)
    return caors::unexpected{status};
  return core::value::map(entries);
}

[[nodiscard]] value_result make_pair_value(const meta::pair_view& view,
                                           const serialization::context& context) {
  if (!view.valid()) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  any_ref first = view.first_ref();
  any_ref second = view.second_ref();
  if (!first.valid() || !second.valid()) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  serialization::context nested_context{};
  if (const error status = context.enter_nested_value(nested_context); status) {
    return caors::unexpected{status};
  }

  value_result encoded_first = make_serialized_value(first, nested_context);
  if (encoded_first.failed()) {
    return encoded_first;
  }

  value_result encoded_second = make_serialized_value(second, nested_context);
  if (encoded_second.failed()) {
    return encoded_second;
  }

  vector<core::sequence_element> elements;
  elements.reserve(2);
  elements.push_back({{}, *std::move(encoded_first)});
  elements.push_back({{}, *std::move(encoded_second)});

  return core::value::sequence(core::sequence_mode::positional, elements);
}

[[nodiscard]] value_result make_tuple_value(const meta::tuple_view& view,
                                            const serialization::context& context) {
  if (!view.valid()) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  vector<core::sequence_element> elements;
  const std::size_t size = view.size();
  elements.reserve(size);
  for (std::size_t index = 0; index < size; ++index) {
    any_ref element = view.element_ref(index);
    if (!element.valid()) {
      return caors::unexpected{caors::error{errc::unsupported}};
    }

    serialization::context nested_context{};
    if (const error status = context.enter_nested_value(nested_context); status) {
      return caors::unexpected{status};
    }

    value_result encoded = make_serialized_value(element, nested_context);
    if (encoded.failed()) {
      return encoded;
    }

    elements.push_back({{}, *std::move(encoded)});
  }

  return core::value::sequence(core::sequence_mode::positional, elements);
}

[[nodiscard]] value_result
make_variant_value(const meta::cap::variant_view<meta::cap::access::read_only>& view,
                   const serialization::context& context) {
  const std::optional<std::size_t> active = view.index();
  if (!view.valid() || !active.has_value()) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  any_ref value =
      meta::detail::any_ref_access::read_only(view.alternative(*active).try_borrow_const());
  if (!value.valid()) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  serialization::context nested_context{};
  if (const error status = context.enter_nested_value(nested_context); status) {
    return caors::unexpected{status};
  }

  value_result encoded = make_serialized_value(value, nested_context);
  if (encoded.failed()) {
    return encoded;
  }

  vector<core::sequence_element> elements;
  elements.reserve(2);
  elements.push_back({{}, core::value(static_cast<std::uint64_t>(*active))});
  elements.push_back({{}, *std::move(encoded)});

  return core::value::sequence(core::sequence_mode::positional, elements);
}

} // namespace caors::serialization::detail
