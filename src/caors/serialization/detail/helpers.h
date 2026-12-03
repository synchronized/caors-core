// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_HELPERS_H_
#define CAORS_SERIALIZATION_DETAIL_HELPERS_H_

#include "internal.h"

#include "caors/meta/cap/associative.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/cap/set.h"
#include "caors/meta/cap/variant.h"
#include "caors/meta/value/view_factory.h"
#include "caors/serialization/error.h"

namespace caors::serialization::detail {

[[nodiscard]] error read_size_value(field_reader& reader, std::size_t& value);
[[nodiscard]] bool type_uses_inline_indirect_value(const any_ref& value) noexcept;
[[nodiscard]] value_result make_enum_value(const any_ref& value);
[[nodiscard]] error write_enum_value(field_writer& writer, const any_ref& value);
[[nodiscard]] error read_enum_value(field_reader& reader, const any_ref& target);
[[nodiscard]] value_result make_inline_value(const any_ref& host,
                                             const serialization::context& context);
[[nodiscard]] error write_inline_value(field_writer& writer, const any_ref& host,
                                       const serialization::context& context);
[[nodiscard]] error read_inline_value(field_reader& reader, const any_ref& host,
                                      const serialization::context& context);

// 可寻址元素直接借用，代理值由调用方的临时 Any 保活到本次元素编码结束。
[[nodiscard]] inline any_ref
sequence_element_for_read(const meta::cap::sequence_view<meta::cap::access::read_only>& view,
                          std::size_t index, any& temporary,
                          const serialization::context& context) {
  auto location = view.at(index);
  if (location.const_borrowable())
    return meta::detail::any_ref_access::read_only(location.try_borrow_const());
  auto value = location.read(context.effective_scratch_resource());
  if (!value)
    return {};
  temporary = std::move(*value);
  return std::as_const(temporary).ref();
}

[[nodiscard]] error
write_sequence_value(field_writer& writer,
                     const meta::cap::sequence_view<meta::cap::access::read_only>& view,
                     const serialization::context& context);
// visit 的借用仅在回调期间有效。校验声明的长度，并保留首个编码错误。
template <typename View, typename Encode>
error visit_keyed_entries(const View& view, std::size_t count, Encode&& encode) {
  error status{};
  std::size_t index = 0;
  const bool complete = view.visit([&](const auto&... values) {
    if (status)
      return false;
    if (index >= count || !(values.valid() && ...)) {
      status = errc::invalid_field;
      return false;
    }
    status = encode(index++, values...);
    return !status;
  });
  if (status)
    return status;
  return complete && index == count ? error{} : error{errc::invalid_field};
}
[[nodiscard]] error write_set_value(field_writer& writer,
                                    const meta::cap::set_view<meta::cap::access::read_only>& view,
                                    const serialization::context& context);
[[nodiscard]] error
write_associative_value(field_writer& writer,
                        const meta::cap::associative_view<meta::cap::access::read_only>& view,
                        const serialization::context& context);
[[nodiscard]] error write_pair_value(field_writer& writer, const meta::pair_view& view,
                                     const serialization::context& context);
[[nodiscard]] error write_tuple_value(field_writer& writer, const meta::tuple_view& view,
                                      const serialization::context& context);
[[nodiscard]] error
write_variant_value(field_writer& writer,
                    const meta::cap::variant_view<meta::cap::access::read_only>& view,
                    const serialization::context& context);

[[nodiscard]] error read_sequence_value(field_reader& reader, const any_ref& target,
                                        const serialization::context& context);
[[nodiscard]] error read_set_value(field_reader& reader, const any_ref& target,
                                   const serialization::context& context);
[[nodiscard]] error read_associative_value(field_reader& reader, const any_ref& target,
                                           const serialization::context& context);
[[nodiscard]] error read_pair_value(field_reader& reader, const any_ref& target,
                                    const serialization::context& context);
[[nodiscard]] error read_tuple_value(field_reader& reader, const any_ref& target,
                                     const serialization::context& context);
[[nodiscard]] error read_variant_value(field_reader& reader, const any_ref& target,
                                       const serialization::context& context);

/** @brief 为兼容字段后端的嵌套记录构造载荷。 */
[[nodiscard]] value_result make_record_value(const serialization::context& context,
                                             const meta::type& type, const void* object);

[[nodiscard]] value_result
make_sequence_value(const meta::cap::sequence_view<meta::cap::access::read_only>& view,
                    const serialization::context& context);
[[nodiscard]] value_result
make_set_value(const meta::cap::set_view<meta::cap::access::read_only>& view,
               const serialization::context& context);
[[nodiscard]] value_result
make_associative_value(const meta::cap::associative_view<meta::cap::access::read_only>& view,
                       const serialization::context& context);
[[nodiscard]] value_result make_pair_value(const meta::pair_view& view,
                                           const serialization::context& context);
[[nodiscard]] value_result make_tuple_value(const meta::tuple_view& view,
                                            const serialization::context& context);
[[nodiscard]] value_result
make_variant_value(const meta::cap::variant_view<meta::cap::access::read_only>& view,
                   const serialization::context& context);

} // namespace caors::serialization::detail

#endif
