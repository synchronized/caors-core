// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_HELPERS_H_
#define CAORS_SERIALIZATION_DETAIL_HELPERS_H_

#include "internal.h"

#include "caors/meta/cap/map.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/cap/set.h"
#include "caors/meta/cap/variant.h"
#include "caors/meta/value/capabilities.h"
#include "caors/serialization/error.h"

namespace caors::serialization::detail {

[[nodiscard]] error read_size_value(reader& reader, std::size_t& value);
[[nodiscard]] bool type_uses_inline_indirect_value(const any_ref& value) noexcept;
[[nodiscard]] bool type_is_enumeration(const any_ref& value) noexcept;
[[nodiscard]] variant_result make_enum_value(const any_ref& value);
[[nodiscard]] error write_enum_value(writer& writer, const any_ref& value);
[[nodiscard]] error read_enum_value(reader& reader, const any_ref& target);
[[nodiscard]] variant_result make_indirect_serialized_value(const meta::indirect_view& indirect,
                                                            const serialization::context& context);
[[nodiscard]] error write_indirect_serialized_value(writer& writer,
                                                    const meta::indirect_view& indirect,
                                                    const serialization::context& context);
[[nodiscard]] error read_indirect_serialized_value(reader& reader,
                                                   const meta::indirect_view& indirect,
                                                   const serialization::context& context);

// 可寻址元素直接借用，代理值由调用方的临时 Any 保活到本次元素编码结束。
[[nodiscard]] inline any_ref
sequence_element_for_read(const meta::cap::sequence_view<meta::cap::access::read_only>& view,
                          std::size_t index, any& temporary,
                          const serialization::context& context) {
  auto location = view.at(index);
  if (location.const_borrowable())
    return location.try_borrow_const();
  auto value = location.read(context.effective_scratch_resource());
  if (!value)
    return {};
  temporary = std::move(*value);
  return std::as_const(temporary).ref();
}

[[nodiscard]] error
write_sequence_value(writer& writer,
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
[[nodiscard]] error write_set_value(writer& writer,
                                    const meta::cap::set_view<meta::cap::access::read_only>& view,
                                    const serialization::context& context);
[[nodiscard]] error
write_associative_value(writer& writer,
                        const meta::cap::map_view<meta::cap::access::read_only>& view,
                        const serialization::context& context);
[[nodiscard]] error write_pair_value(writer& writer, const meta::pair_view& view,
                                     const serialization::context& context);
[[nodiscard]] error write_tuple_value(writer& writer, const meta::tuple_view& view,
                                      const serialization::context& context);
[[nodiscard]] error
write_variant_value(writer& writer,
                    const meta::cap::variant_view<meta::cap::access::read_only>& view,
                    const serialization::context& context);

[[nodiscard]] error read_sequence_value(reader& reader, const any_ref& target,
                                        const serialization::context& context);
[[nodiscard]] error read_set_value(reader& reader, const any_ref& target,
                                   const serialization::context& context);
[[nodiscard]] error read_associative_value(reader& reader, const any_ref& target,
                                           const serialization::context& context);
[[nodiscard]] error read_pair_value(reader& reader, const any_ref& target,
                                    const serialization::context& context);
[[nodiscard]] error read_tuple_value(reader& reader, const any_ref& target,
                                     const serialization::context& context);
[[nodiscard]] error read_variant_value(reader& reader, const any_ref& target,
                                       const serialization::context& context);

[[nodiscard]] variant_result
make_sequence_value(const meta::cap::sequence_view<meta::cap::access::read_only>& view,
                    const serialization::context& context);
[[nodiscard]] variant_result
make_set_value(const meta::cap::set_view<meta::cap::access::read_only>& view,
               const serialization::context& context);
[[nodiscard]] variant_result
make_associative_value(const meta::cap::map_view<meta::cap::access::read_only>& view,
                       const serialization::context& context);
[[nodiscard]] variant_result make_pair_value(const meta::pair_view& view,
                                             const serialization::context& context);
[[nodiscard]] variant_result make_tuple_value(const meta::tuple_view& view,
                                              const serialization::context& context);
[[nodiscard]] variant_result
make_variant_value(const meta::cap::variant_view<meta::cap::access::read_only>& view,
                   const serialization::context& context);

} // namespace caors::serialization::detail

#endif
