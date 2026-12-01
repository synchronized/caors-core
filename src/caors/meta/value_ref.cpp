// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/value/value_ref.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/value/view_factory.h"

namespace caors::meta {
namespace {

result<void> written(bool success) {
  if (!success)
    return unexpected{error{registration_errc::invalid_field}};
  return {};
}

struct direct_location {
  any_ref target;

  location_access access() const {
    const auto* storage = target.get_type().get_raw_ops<value_storage_ops>();
    const bool mut = target.mutable_data() != nullptr;
    return {target.valid(),
            storage && storage->ops.clone,
            target.valid(),
            mut,
            mut && storage && storage->ops.assign,
            mut && storage && storage->ops.move_assign};
  }
  bool aliases_owner(const any& owner) const { return owner.data() == target.data(); }
  any_ref borrow_const() const { return target; }
  any_ref borrow_mutable() const { return target; }
  result<any> read(memory_resource* r) const {
    return any::copy_from_raw(target.get_type(), target.data(), r);
  }
  result<void> write_copy(const any_ref& source) const {
    const auto* storage = target.get_type().get_raw_ops<value_storage_ops>();
    return written(target.data() == source.data() ||
                   storage->ops.assign(target.mutable_data(), source.data()));
  }
  result<void> write_move(any& source) const {
    const auto* storage = target.get_type().get_raw_ops<value_storage_ops>();
    return written(storage->ops.move_assign(target.mutable_data(), source.mutable_data()));
  }
};

bool contains_host(const any& owner, const void* host) {
  const auto address = reinterpret_cast<std::uintptr_t>(host);
  const auto start = reinterpret_cast<std::uintptr_t>(owner.data());
  return address >= start && address - start < owner.size();
}

struct indexed_address {
  any_ref host;
  type element;
  const cap::sequence_ops* sequence;
  const cap::sequence_identity_ops* identity;
  std::size_t index;
  base::guid id;

  any_ref current() const {
    if (!host.valid())
      return {};
    auto position = index;
    if (identity) {
      auto found = identity->find_index(host.data(), id);
      if (!found)
        return {};
      position = *found;
    }
    if (host.writable() && sequence->mutable_element) {
      if (auto* value = sequence->mutable_element(host.mutable_data(), position))
        return detail::any_ref_access::from_erased(element, value, true);
    }
    return detail::any_ref_access::from_erased(element, sequence->element(host.data(), position),
                                               false);
  }
};

struct optional_address {
  any_ref host;
  type element;
  const cap::optional_ops* ops;

  any_ref current() const {
    if (!host.valid() || !ops->has_value(host.data()))
      return {};
    if (host.writable() && ops->mutable_value) {
      if (auto* value = ops->mutable_value(host.mutable_data()))
        return detail::any_ref_access::from_erased(element, value, true);
    }
    return detail::any_ref_access::from_erased(element, ops->value(host.data()), false);
  }
};

struct variant_address {
  any_ref host;
  type element;
  const cap::variant_ops* ops;
  std::size_t index;
  any_ref current() const {
    if (!host.valid() || ops->index(host.data()) != index)
      return {};
    if (host.writable() && ops->mutable_value) {
      if (auto* value = ops->mutable_value(host.mutable_data(), index))
        return detail::any_ref_access::from_erased(element, value, true);
    }
    return detail::any_ref_access::from_erased(element, ops->value(host.data(), index), false);
  }
};

struct mapped_address {
  any_ref host;
  type element;
  const cap::map_ops* ops;
  any key;

  any_ref current() const {
    if (!host.valid())
      return {};
    if (host.writable() && ops->find_mutable) {
      if (auto* value = ops->find_mutable(host.mutable_data(), key.data()))
        return detail::any_ref_access::from_erased(element, value, true);
    }
    return detail::any_ref_access::from_erased(element, ops->find(host.data(), key.data()), false);
  }
};

template <typename Address> struct located_element {
  Address address;
  location_access access() const { return direct_location{address.current()}.access(); }
  any_ref borrow_const() const { return address.current(); }
  any_ref borrow_mutable() const { return address.current(); }
  bool aliases_owner(const any& owner) const {
    return contains_host(owner, address.host.data()) || owner.data() == address.current().data();
  }
  result<any> read(memory_resource* r) const { return direct_location{address.current()}.read(r); }
  result<void> write_copy(const any_ref& source) const {
    auto target = address.current();
    if (!target.mutable_data())
      return written(false);
    return direct_location{target}.write_copy(source);
  }
  result<void> write_move(any& source) const {
    auto target = address.current();
    if (!target.mutable_data())
      return written(false);
    return direct_location{target}.write_move(source);
  }
};

struct property_location {
  property_binding binding;
  any_ref host;

  location_access access() const {
    const bool available = binding.accepts(host);
    const auto* storage = binding.value_type().get_raw_ops<value_storage_ops>();
    const bool mut = host.mutable_data() != nullptr;
    const bool direct = mut && binding.can_borrow_mutable() && !binding.can_set();
    return {available,
            !binding.can_borrow() || (storage && storage->ops.clone),
            binding.can_borrow(),
            direct,
            (mut && binding.can_set_copy()) || (direct && storage && storage->ops.assign),
            (mut && binding.can_set_move()) || (direct && storage && storage->ops.move_assign)};
  }
  bool aliases_owner(const any& owner) const {
    // 宿主也可能是候选对象中的基类或成员子对象。
    return contains_host(owner, host.data());
  }
  any_ref borrow_const() const { return binding.borrow(host); }
  any_ref borrow_mutable() const { return binding.borrow_mutable(host); }
  result<any> read(memory_resource* r) const { return binding.read(host, r); }
  result<void> write_copy(const any_ref& source) const {
    if (binding.can_set())
      return written(binding.set_copy(host, source));
    return direct_location{borrow_mutable()}.write_copy(source);
  }
  result<void> write_move(any& source) const {
    if (binding.can_set())
      return written(binding.set_move(host, source));
    return direct_location{borrow_mutable()}.write_move(source);
  }
};

} // namespace

template <bool Mutable> basic_value_ref<Mutable> basic_value_ref<Mutable>::direct(any_ref object) {
  auto native = object.get_type();
  return locate(std::move(native), direct_location{std::move(object)});
}

template <bool Mutable>
basic_value_ref<Mutable> basic_value_ref<Mutable>::property(property_binding binding,
                                                            any_ref host) {
  if (!binding.accepts(host))
    return {};
  auto native = binding.value_type();
  return locate(std::move(native), property_location{std::move(binding), std::move(host)});
}

template <bool Mutable>
basic_value_ref<Mutable> basic_value_ref<Mutable>::sequence_element(any_ref host,
                                                                    std::size_t index) {
  return bound_element(host, detail::selected_binding<cap::sequence>(host.get_type()), nullptr,
                       index, {});
}

template <bool Mutable>
basic_value_ref<Mutable> basic_value_ref<Mutable>::identified_element(any_ref host, base::guid id) {
  if (!id)
    return {};
  return bound_element(host, detail::selected_binding<cap::sequence>(host.get_type()),
                       detail::selected_binding<cap::sequence_identity>(host.get_type()), 0, id);
}

template <bool Mutable>
basic_value_ref<Mutable> basic_value_ref<Mutable>::bound_element(
    any_ref host, const cap::capability_binding<cap::sequence>* sequence,
    const cap::capability_binding<cap::sequence_identity>* identity, std::size_t index,
    base::guid id) {
  if (!host.valid() || !sequence || (id && !identity))
    return {};
  auto element = sequence->data.element_type(host.get_type());
  if (!element || detail::type_access::registry_of(element) !=
                      detail::type_access::registry_of(host.get_type()))
    return {};
  if constexpr (!Mutable)
    host = detail::any_ref_access::from_erased(host.get_type(), host.data(), false);
  return locate(element,
                located_element<indexed_address>{{host, element, &sequence->ops,
                                                  identity ? &identity->ops : nullptr, index, id}});
}

template <bool Mutable>
basic_value_ref<Mutable> basic_value_ref<Mutable>::bound_mapped(
    any_ref host, const cap::capability_binding<cap::map>* binding, any_ref key) {
  if (!binding || !host.valid() || !key.valid() ||
      !binding->data.key_type(host.get_type()).same_context_type(key.get_type()))
    return {};
  auto element = binding->data.mapped_type(host.get_type());
  if (!element || detail::type_access::registry_of(element) !=
                      detail::type_access::registry_of(host.get_type()))
    return {};
  auto owned = any::copy_from_raw(key.get_type(), key.data());
  if (!owned)
    return {};
  if constexpr (!Mutable)
    host = detail::any_ref_access::from_erased(host.get_type(), host.data(), false);
  return locate(element,
                located_element<mapped_address>{{host, element, &binding->ops, std::move(owned)}});
}

template <bool Mutable>
basic_value_ref<Mutable>
basic_value_ref<Mutable>::bound_optional(any_ref host,
                                         const cap::capability_binding<cap::optional>* binding) {
  if (!binding || !host.valid())
    return {};
  const auto element = binding->data.value_type(host.get_type());
  if (!element || detail::type_access::registry_of(element) !=
                      detail::type_access::registry_of(host.get_type()))
    return {};
  if constexpr (!Mutable)
    host = detail::any_ref_access::from_erased(host.get_type(), host.data(), false);
  return locate(element, located_element<optional_address>{{host, element, &binding->ops}});
}

template <bool Mutable>
basic_value_ref<Mutable> basic_value_ref<Mutable>::bound_variant(
    any_ref host, const cap::capability_binding<cap::variant>* binding, std::size_t index) {
  if (!binding || !host.valid() || index >= binding->data.count)
    return {};
  auto element = binding->data.alternative_type(host.get_type(), index);
  if (!element || detail::type_access::registry_of(element) !=
                      detail::type_access::registry_of(host.get_type()))
    return {};
  if constexpr (!Mutable)
    host = detail::any_ref_access::from_erased(host.get_type(), host.data(), false);
  return locate(element, located_element<variant_address>{{host, element, &binding->ops, index}});
}

template class basic_value_ref<true>;
template class basic_value_ref<false>;

} // namespace caors::meta
