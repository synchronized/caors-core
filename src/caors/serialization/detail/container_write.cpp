// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "helpers.h"

namespace caors::serialization::detail {

[[nodiscard]] error
write_sequence_value(field_writer& writer,
                     const meta::cap::sequence_view<meta::cap::access::read_only>& view,
                     const serialization::context& context) {
  const auto size = view.size();

  error status = writer.begin_array(size);
  if (status) {
    return status;
  }

  for (std::size_t index = 0; index < size; ++index) {
    status = writer.begin_element(index);
    if (status) {
      return status;
    }

    any temporary;
    any_ref element = sequence_element_for_read(view, index, temporary, context);
    if (!element.valid()) {
      return {errc::unsupported};
    }

    serialization::context nested_context{};
    if (const error nested_status = context.enter_nested_value(nested_context); nested_status) {
      return nested_status;
    }

    status = write_serialized_value(writer, element, nested_context);
    if (status) {
      return status;
    }

    status = writer.end_element();
    if (status) {
      return status;
    }
  }

  return writer.end_array();
}

[[nodiscard]] error write_set_value(field_writer& output,
                                    const meta::cap::set_view<meta::cap::access::read_only>& view,
                                    const serialization::context& context) {
  const auto size = view.size();
  if (auto status = output.begin_array(size))
    return status;
  auto status =
      visit_keyed_entries(view, size, [&](std::size_t index, const any_ref& element) -> error {
        if (auto step = output.begin_element(index))
          return step;

        serialization::context nested_context{};
        if (const error nested_status = context.enter_nested_value(nested_context); nested_status) {
          return nested_status;
        }

        if (auto step = write_serialized_value(output, element, nested_context))
          return step;

        return output.end_element();
      });
  if (status)
    return status;
  return output.end_array();
}

[[nodiscard]] error
write_associative_value(field_writer& output,
                        const meta::cap::associative_view<meta::cap::access::read_only>& view,
                        const serialization::context& context) {
  const auto size = view.size();
  if (auto status = output.begin_dictionary(size))
    return status;
  auto status = visit_keyed_entries(
      view, size, [&](std::size_t index, const any_ref& key, const any_ref& value) -> error {
        if (auto step = output.begin_entry(index))
          return step;

        if (auto step = output.begin_key())
          return step;

        serialization::context nested_context{};
        if (const error nested_status = context.enter_nested_value(nested_context); nested_status) {
          return nested_status;
        }

        if (auto step = write_serialized_value(output, key, nested_context))
          return step;

        if (auto step = output.end_key())
          return step;

        if (auto step = output.begin_value())
          return step;

        if (auto step = write_serialized_value(output, value, nested_context))
          return step;

        if (auto step = output.end_value())
          return step;

        return output.end_entry();
      });
  if (status)
    return status;
  return output.end_dictionary();
}

[[nodiscard]] error write_pair_value(field_writer& writer, const meta::pair_view& view,
                                     const serialization::context& context) {
  if (!view.valid()) {
    return {errc::unsupported};
  }

  error status = writer.begin_array(2);
  if (status) {
    return status;
  }

  status = writer.begin_element(0);
  if (status) {
    return status;
  }

  any_ref first = view.first_ref();
  if (!first.valid()) {
    return {errc::unsupported};
  }

  serialization::context nested_context{};
  if (const error nested_status = context.enter_nested_value(nested_context); nested_status) {
    return nested_status;
  }

  status = write_serialized_value(writer, first, nested_context);
  if (status) {
    return status;
  }

  status = writer.end_element();
  if (status) {
    return status;
  }

  status = writer.begin_element(1);
  if (status) {
    return status;
  }

  any_ref second = view.second_ref();
  if (!second.valid()) {
    return {errc::unsupported};
  }

  status = write_serialized_value(writer, second, nested_context);
  if (status) {
    return status;
  }

  status = writer.end_element();
  if (status) {
    return status;
  }

  return writer.end_array();
}

[[nodiscard]] error write_tuple_value(field_writer& writer, const meta::tuple_view& view,
                                      const serialization::context& context) {
  if (!view.valid()) {
    return {errc::unsupported};
  }

  const std::size_t size = view.size();
  error status = writer.begin_array(size);
  if (status) {
    return status;
  }

  for (std::size_t index = 0; index < size; ++index) {
    status = writer.begin_element(index);
    if (status) {
      return status;
    }

    any_ref element = view.element_ref(index);
    if (!element.valid()) {
      return {errc::unsupported};
    }

    serialization::context nested_context{};
    if (const error nested_status = context.enter_nested_value(nested_context); nested_status) {
      return nested_status;
    }

    status = write_serialized_value(writer, element, nested_context);
    if (status) {
      return status;
    }

    status = writer.end_element();
    if (status) {
      return status;
    }
  }

  return writer.end_array();
}

[[nodiscard]] error
write_variant_value(field_writer& writer,
                    const meta::cap::variant_view<meta::cap::access::read_only>& view,
                    const serialization::context& context) {
  const std::optional<std::size_t> active = view.index();
  if (!view.valid() || !active.has_value()) {
    return {errc::unsupported};
  }

  error status = writer.begin_array(2);
  if (status) {
    return status;
  }

  status = writer.begin_element(0);
  if (status) {
    return status;
  }

  status = writer.write_u64(static_cast<std::uint64_t>(*active));
  if (status) {
    return status;
  }

  status = writer.end_element();
  if (status) {
    return status;
  }

  status = writer.begin_element(1);
  if (status) {
    return status;
  }

  any_ref value =
      meta::detail::any_ref_access::read_only(view.alternative(*active).try_borrow_const());
  if (!value.valid()) {
    return {errc::unsupported};
  }

  serialization::context nested_context{};
  if (const error nested_status = context.enter_nested_value(nested_context); nested_status) {
    return nested_status;
  }

  status = write_serialized_value(writer, value, nested_context);
  if (status) {
    return status;
  }

  status = writer.end_element();
  if (status) {
    return status;
  }

  return writer.end_array();
}

} // namespace caors::serialization::detail
