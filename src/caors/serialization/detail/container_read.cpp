// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/sequence_identity.h"
#include "caors/meta/detail/call_guard.h"
#include "caors/meta/detail/keyed_storage.h"
#include "caors/meta/detail/sequence_storage.h"
#include "caors/serialization/error.h"
#include "helpers.h"

#include "caors/serialization/detail/scratch_memory.h"
#include "construction.h"

#include <optional>

namespace caors::serialization::detail {

[[nodiscard]] error read_sequence_value(reader& reader, const any_ref& target,
                                        const serialization::context& context) {
  const meta::detail::layer_call_guard guard{target.get_type()};
  if (!guard || target.get_type().capability<meta::cap::sequence_identity>())
    return errc::unsupported;
  const auto facade = target.get_type().capability<meta::cap::sequence>();
  auto bound = facade.bind<meta::cap::access::read_write>(target);
  if (!bound)
    return errc::unsupported;
  const auto* binding = meta::detail::selected_binding<meta::cap::sequence>(target.get_type());
  const bool borrowed = !facade.owns_elements();
  if (borrowed && ((!binding->ops.mutable_element && !binding->ops.write_proxy) ||
                   !context.satisfies(serialization::decode_requirement::caller_buffer)))
    return errc::unsupported;

  std::size_t count = 0;
  if (auto status = reader.begin_array(count))
    return status;
  if ((facade.fixed_extent() != meta::cap::dynamic_sequence_size &&
       count != facade.fixed_extent()) ||
      (borrowed && count != bound->size()))
    return errc::invalid_argument;

  scratch_memory_scope scratch{context.effective_scratch_resource()};
  vector<any> elements{allocator<any>{scratch.resource()}};
  elements.reserve(count);
  const auto element_type = facade.element_type();
  for (std::size_t i = 0; i < count; ++i) {
    if (auto status = reader.begin_element(i))
      return status;
    any candidate;
    if (borrowed) {
      auto slot = bound->at(i);
      if (!slot.writable())
        return errc::unsupported;
      auto copy = slot.read(context.effective_result_resource());
      if (!copy)
        return errc::unsupported;
      candidate = std::move(*copy);
    } else {
      candidate = construct_value(element_type, context, construction_site::sequence_element, i);
      if (!candidate)
        return errc::invalid_type;
    }
    serialization::context nested{};
    if (auto status = context.enter_nested_value(nested))
      return status;
    if (auto status = read_serialized_value(reader, candidate.ref(), nested))
      return status;
    if (auto status = reader.end_element())
      return status;
    elements.push_back(std::move(candidate));
  }
  if (auto status = reader.end_array())
    return status;

  if (borrowed) {
    for (std::size_t i = 0; i < count; ++i)
      if (!bound->at(i).set(std::move(elements[i])))
        return errc::invalid_field;
    return {};
  }

  if (auto* storage = meta::detail::native_sequence_storage(target.get_type(), binding);
      storage && storage->replace) {
    vector<void*> addresses{allocator<void*>{scratch.resource()}};
    addresses.reserve(count);
    for (auto& element : elements)
      addresses.push_back(element.mutable_data());
    return storage->replace(target.mutable_data(), addresses) ? error{}
                                                              : error{errc::invalid_field};
  }
  // 自定义序列可以只提供标准结构编辑操作。在可复制宿主的临时对象上完成编辑后提交。
  auto temporary = target.assignable() ? any::copy_from_raw(target.get_type(), target.data(),
                                                            context.effective_result_resource())
                                       : any{};
  auto view =
      temporary ? facade.bind<meta::cap::access::read_write>(temporary.ref()) : std::move(bound);
  if (!view)
    return errc::invalid_type;
  if (facade.resizable()) {
    for (auto n = view->size(); n; --n)
      if (!view->erase(n - 1))
        return errc::invalid_field;
    for (std::size_t i = 0; i < count; ++i)
      if (!view->insert(i, std::move(elements[i])))
        return errc::invalid_field;
  } else {
    if (count != view->size())
      return errc::invalid_argument;
    for (std::size_t i = 0; i < count; ++i)
      if (!view->at(i).set(std::move(elements[i])))
        return errc::invalid_field;
  }
  return !temporary || target.try_set(temporary) ? error{} : error{errc::invalid_field};
}

namespace {
struct decoded_keys {
  explicit decoded_keys(memory_resource* scratch)
      : keys(allocator<any>{scratch}), mapped(allocator<any>{scratch}) {}
  vector<any> keys;
  vector<any> mapped;
};

template <typename Contract>
error install_keyed(const any_ref& target, const meta::cap::capability_binding<Contract>* binding,
                    decoded_keys& decoded, const serialization::context& context,
                    memory_resource* scratch) {
  constexpr bool map = std::same_as<Contract, meta::cap::map>;
  if (const auto* native = meta::detail::native_keyed_storage(target.get_type(), binding);
      native && native->replace) {
    auto addresses = [scratch](auto& entries) {
      vector<void*> values{allocator<void*>{scratch}};
      values.reserve(entries.size());
      for (auto& entry : entries)
        values.push_back(entry.mutable_data());
      return values;
    };
    auto keys = addresses(decoded.keys);
    if (native->first_duplicate(target.data(), keys, scratch) != keys.size())
      return errc::already_exists;
    auto values = addresses(decoded.mapped);
    return native->replace(target.mutable_data(), keys, values) ? error{}
                                                                : error{errc::invalid_field};
  }

  // 自定义映射沿所选绑定编辑。先复制现有键，避免在 visit 回调内修改宿主结构。
  auto staged = target.assignable() ? any::copy_from_raw(target.get_type(), target.data(),
                                                         context.effective_result_resource())
                                    : any{};
  auto view =
      (staged ? staged.ref() : target).capability<Contract, meta::cap::access::read_write>();
  if (!view)
    return errc::invalid_field;
  vector<any> previous{allocator<any>{scratch}};
  const auto size = view->size();
  previous.reserve(size);
  auto visited = visit_keyed_entries(
      *view, size, [&](std::size_t, const any_ref& key, const auto&...) -> error {
        auto saved = any::copy_from_raw(key.get_type(), key.data(), scratch);
        if (!saved)
          return errc::unsupported;
        previous.push_back(std::move(saved));
        return {};
      });
  if (visited)
    return visited;
  for (auto& key : previous)
    if (!view->erase(key.ref()))
      return errc::invalid_field;
  for (std::size_t i = 0; i < decoded.keys.size(); ++i) {
    const auto key = decoded.keys[i].ref();
    if (view->contains(key))
      return errc::already_exists;
    if constexpr (map) {
      if (!view->insert(key, std::move(decoded.mapped[i])))
        return errc::invalid_field;
    } else if (!view->insert(key))
      return errc::invalid_field;
  }
  return !staged || target.try_set(staged) ? error{} : error{errc::invalid_field};
}
} // namespace

[[nodiscard]] error read_set_value(reader& reader, const any_ref& target,
                                   const serialization::context& context) {
  const meta::detail::layer_call_guard guard{target.get_type()};
  if (!guard)
    return errc::unsupported;
  const auto facade = target.get_type().capability<meta::cap::set>();
  const auto* binding = meta::detail::selected_binding<meta::cap::set>(target.get_type());
  if (!facade || !binding->ops.insert || !binding->ops.erase)
    return errc::unsupported;
  std::size_t size = 0;
  if (auto status = reader.begin_array(size))
    return status;
  scratch_memory_scope scratch{context.effective_scratch_resource()};
  decoded_keys decoded{scratch.resource()};
  decoded.keys.reserve(size);
  const auto type = facade.key_type();
  for (std::size_t i = 0; i < size; ++i) {
    if (auto status = reader.begin_element(i))
      return status;
    any key = construct_value(type, context, construction_site::set_element, i);
    if (!type.same_context_type(key.get_type()))
      return errc::invalid_type;
    serialization::context nested{};
    if (auto status = context.enter_nested_value(nested))
      return status;
    if (auto status = read_serialized_value(reader, key.ref(), nested))
      return status;
    if (auto status = reader.end_element())
      return status;
    decoded.keys.push_back(std::move(key));
  }
  if (auto status = reader.end_array())
    return status;
  return install_keyed(target, binding, decoded, context, scratch.resource());
}

[[nodiscard]] error read_associative_value(reader& reader, const any_ref& target,
                                           const serialization::context& context) {
  const meta::detail::layer_call_guard guard{target.get_type()};
  if (!guard)
    return errc::unsupported;
  const auto facade = target.get_type().capability<meta::cap::map>();
  const auto* binding = meta::detail::selected_binding<meta::cap::map>(target.get_type());
  if (!facade || !binding->ops.insert || !binding->ops.erase)
    return errc::unsupported;
  std::size_t size = 0;
  if (auto status = reader.begin_dictionary(size))
    return status;
  scratch_memory_scope scratch{context.effective_scratch_resource()};
  decoded_keys decoded{scratch.resource()};
  decoded.keys.reserve(size);
  decoded.mapped.reserve(size);
  const auto key_type = facade.key_type();
  const auto mapped_type = facade.mapped_type();
  for (std::size_t i = 0; i < size; ++i) {
    if (auto status = reader.begin_entry(i))
      return status;
    any key = construct_value(key_type, context, construction_site::associative_key, i);
    any value = construct_value(mapped_type, context, construction_site::associative_value, i);
    if (!key_type.same_context_type(key.get_type()) ||
        !mapped_type.same_context_type(value.get_type()))
      return errc::invalid_type;
    serialization::context nested{};
    if (auto status = context.enter_nested_value(nested))
      return status;
    if (auto status = reader.begin_key())
      return status;
    if (auto status = read_serialized_value(reader, key.ref(), nested))
      return status;
    if (auto status = reader.end_key())
      return status;
    if (auto status = reader.begin_value())
      return status;
    if (auto status = read_serialized_value(reader, value.ref(), nested))
      return status;
    if (auto status = reader.end_value())
      return status;
    if (auto status = reader.end_entry())
      return status;
    decoded.keys.push_back(std::move(key));
    decoded.mapped.push_back(std::move(value));
  }
  if (auto status = reader.end_dictionary())
    return status;
  return install_keyed(target, binding, decoded, context, scratch.resource());
}

[[nodiscard]] error read_pair_into_view(reader& reader, const meta::pair_view& view,
                                        const serialization::context& context) {
  if (!view.valid() || !view.writable()) {
    return {errc::invalid_field};
  }

  std::size_t size = 0;
  error status = reader.begin_array(size);
  if (status) {
    return status;
  }

  if (size != 2) {
    return {errc::invalid_argument};
  }

  status = reader.begin_element(0);
  if (status) {
    return status;
  }

  any_ref first = view.first_ref();
  if (!first.valid() || !first.writable()) {
    return {errc::invalid_field};
  }

  serialization::context nested_context{};
  if (const error nested_status = context.enter_nested_value(nested_context); nested_status) {
    return nested_status;
  }

  status = read_serialized_value(reader, first, nested_context);
  if (status) {
    return status;
  }

  status = reader.end_element();
  if (status) {
    return status;
  }

  status = reader.begin_element(1);
  if (status) {
    return status;
  }

  any_ref second = view.second_ref();
  if (!second.valid() || !second.writable()) {
    return {errc::invalid_field};
  }

  status = read_serialized_value(reader, second, nested_context);
  if (status) {
    return status;
  }

  status = reader.end_element();
  if (status) {
    return status;
  }

  return reader.end_array();
}

[[nodiscard]] error read_pair_value(reader& reader, const any_ref& target,
                                    const serialization::context& context) {
  if (target.assignable()) {
    any decoded = default_construct_for(target, context);
    if (decoded.valid()) {
      error status =
          read_pair_into_view(reader, decoded.get_capability<meta::pair_capability>(), context);
      if (status) {
        return status;
      }

      if (!target.try_set(decoded)) {
        return {errc::invalid_field};
      }

      return {};
    }
  }

  return read_pair_into_view(reader, target.get_capability<meta::pair_capability>(), context);
}

[[nodiscard]] error read_tuple_into_view(reader& reader, const meta::tuple_view& view,
                                         const serialization::context& context) {
  if (!view.valid() || !view.writable()) {
    return {errc::invalid_field};
  }

  std::size_t size = 0;
  error status = reader.begin_array(size);
  if (status) {
    return status;
  }

  if (size != view.size()) {
    return {errc::invalid_argument};
  }

  for (std::size_t index = 0; index < size; ++index) {
    status = reader.begin_element(index);
    if (status) {
      return status;
    }

    any_ref element = view.element_ref(index);
    if (!element.valid() || !element.writable()) {
      return {errc::invalid_field};
    }

    serialization::context nested_context{};
    if (const error nested_status = context.enter_nested_value(nested_context); nested_status) {
      return nested_status;
    }

    status = read_serialized_value(reader, element, nested_context);
    if (status) {
      return status;
    }

    status = reader.end_element();
    if (status) {
      return status;
    }
  }

  return reader.end_array();
}

[[nodiscard]] error read_tuple_value(reader& reader, const any_ref& target,
                                     const serialization::context& context) {
  if (target.assignable()) {
    any decoded = default_construct_for(target, context);
    if (decoded.valid()) {
      error status =
          read_tuple_into_view(reader, decoded.get_capability<meta::tuple_capability>(), context);
      if (status) {
        return status;
      }

      if (!target.try_set(decoded)) {
        return {errc::invalid_field};
      }

      return {};
    }
  }

  return read_tuple_into_view(reader, target.get_capability<meta::tuple_capability>(), context);
}

[[nodiscard]] error read_variant_into_view(reader& reader, const meta::variant_view& view,
                                           const serialization::context& context) {
  if (!view.valid() || !view.writable()) {
    return {errc::invalid_field};
  }

  std::size_t size = 0;
  error status = reader.begin_array(size);
  if (status) {
    return status;
  }

  if (size != 2) {
    return {errc::invalid_argument};
  }

  status = reader.begin_element(0);
  if (status) {
    return status;
  }

  std::size_t active = 0;
  status = read_size_value(reader, active);
  if (status) {
    return status;
  }

  if (active >= view.size()) {
    return {errc::invalid_argument};
  }

  status = reader.end_element();
  if (status) {
    return status;
  }

  status = reader.begin_element(1);
  if (status) {
    return status;
  }

  serialization::context nested_context{};
  if (const error nested_status = context.enter_nested_value(nested_context); nested_status) {
    return nested_status;
  }

  if (view.emplace(active, context.effective_result_resource())) {
    any_ref value = view.value_ref();
    if (!value.valid() || !value.writable()) {
      return {errc::invalid_field};
    }

    status = read_serialized_value(reader, value, nested_context);
    if (status) {
      return status;
    }
  } else {
    const std::optional<meta::type> alternative_type = view.get_alternative_type(active);
    if (!alternative_type.has_value()) {
      return {errc::invalid_argument};
    }

    any decoded =
        construct_value(*alternative_type, context, construction_site::variant_alternative, active);
    if (!decoded.valid()) {
      return {errc::invalid_type};
    }

    status = read_serialized_value(reader, decoded.ref(), nested_context);
    if (status) {
      return status;
    }

    if (!view.set_value(active, decoded)) {
      return {errc::invalid_field};
    }
  }

  status = reader.end_element();
  if (status) {
    return status;
  }

  return reader.end_array();
}

[[nodiscard]] error read_variant_value(reader& reader, const any_ref& target,
                                       const serialization::context& context) {
  if (target.assignable()) {
    any decoded = target.to_any();
    if (!decoded.valid()) {
      decoded = default_construct_for(target, context);
    }

    if (decoded.valid()) {
      error status = read_variant_into_view(
          reader, decoded.get_capability<meta::variant_capability>(), context);
      if (status) {
        return status;
      }

      if (!target.try_set(decoded)) {
        return {errc::invalid_field};
      }

      return {};
    }
  }

  return read_variant_into_view(reader, target.get_capability<meta::variant_capability>(), context);
}

} // namespace caors::serialization::detail
