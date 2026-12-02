// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/value/value_ref.h"
#include "caors/meta/cap/owned_object.h"
#include "caors/meta/cap/sequence/visit.h"
#include "caors/meta/detail/call_guard.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/value/key_step.h"
#include "caors/meta/value/view_factory.h"

namespace caors::meta {
namespace {

result<void> written(bool success) {
  if (!success)
    return unexpected{error{registration_errc::invalid_field}};
  return {};
}

bool contains_host(const any& owner, const void* host) {
  const auto address = reinterpret_cast<std::uintptr_t>(host);
  const auto start = reinterpret_cast<std::uintptr_t>(owner.data());
  return address >= start && address - start < owner.size();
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
  bool aliases_owner(const any& owner) const { return contains_host(owner, target.data()); }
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

struct indexed_address {
  any_ref host;
  type element;
  const cap::sequence_ops* sequence;
  const cap::sequence_identity_ops* identity;
  std::size_t index;
  base::guid id;

  std::optional<std::size_t> position() const {
    if (!host.valid())
      return {};
    return identity ? identity->find_index(host.data(), id) : std::optional{index};
  }

  any_ref current() const {
    const detail::layer_call_guard guard{host.get_type()};
    if (!guard)
      return {};
    auto at = position();
    if (!at)
      return {};
    if (host.writable() && sequence->mutable_element) {
      if (auto* value = sequence->mutable_element(host.mutable_data(), *at))
        return detail::any_ref_access::from_erased(element, value, true);
    }
    return detail::any_ref_access::from_erased(element, sequence->element(host.data(), *at), false);
  }
};

struct proxy_location {
  indexed_address address;

  location_access access() const {
    const detail::layer_call_guard guard{address.host.get_type()};
    auto at = guard ? address.position() : std::nullopt;
    const bool available = at && *at < address.sequence->size(address.host.data());
    const bool writable = available && address.host.writable() && address.sequence->write_proxy;
    const auto* storage = address.element.get_raw_ops<value_storage_ops>();
    return {available, available && storage && storage->ops.clone, false, false, writable, false};
  }
  any_ref borrow_const() const { return {}; }
  any_ref borrow_mutable() const { return {}; }
  bool aliases_owner(const any& owner) const { return contains_host(owner, address.host.data()); }
  result<any> read(memory_resource* resource) const {
    any copy;
    const detail::layer_call_guard guard{address.host.get_type()};
    auto at = guard ? address.position() : std::nullopt;
    if (!at ||
        !cap::detail::visit_sequence_element(
            *address.sequence, address.host.data(), *at,
            [&](const void* p) { copy = any::copy_from_raw(address.element, p, resource); }) ||
        !copy)
      return unexpected{error{registration_errc::invalid_field}};
    return copy;
  }
  result<void> write_copy(const any_ref& source) const {
    const detail::layer_call_guard guard{address.host.get_type()};
    auto at = guard ? address.position() : std::nullopt;
    return written(at && address.host.writable() && address.sequence->write_proxy &&
                   address.sequence->write_proxy(address.host.mutable_data(), *at, source.data()));
  }
  result<void> write_move(any& source) const { return write_copy(std::as_const(source).ref()); }
};

struct optional_address {
  any_ref host;
  type element;
  const cap::optional_ops* ops;

  any_ref current() const {
    const detail::layer_call_guard guard{host.get_type()};
    const void* data = host.data();
    if (!guard || !data || !ops->has_value(data))
      return {};
    if (void* writable = host.mutable_data(); writable && ops->mutable_value) {
      if (auto* value = ops->mutable_value(writable))
        return detail::any_ref_access::from_erased(element, value, true);
    }
    return detail::any_ref_access::from_erased(element, ops->value(data), false);
  }
};

struct variant_address {
  any_ref host;
  type element;
  const cap::variant_ops* ops;
  std::size_t index;
  any_ref current() const {
    const detail::layer_call_guard guard{host.get_type()};
    if (!guard || !host.valid() || ops->index(host.data()) != index)
      return {};
    if (host.writable() && ops->mutable_value) {
      if (auto* value = ops->mutable_value(host.mutable_data(), index))
        return detail::any_ref_access::from_erased(element, value, true);
    }
    return detail::any_ref_access::from_erased(element, ops->value(host.data(), index), false);
  }
};

template <cap::access A> struct owned_address {
  any_ref host;
  cap::owned_object_view<A> owner;
  type element;
  any_ref current() const {
    auto object = owner.object();
    return element.same_context_type(object.get_type()) ? object : any_ref{};
  }
};

struct mapped_address {
  any_ref host;
  type element;
  const cap::associative_ops* ops;
  key_step key;

  any_ref current() const {
    const detail::layer_call_guard guard{host.get_type()};
    if (!guard || !host.valid())
      return {};
    if (host.writable() && ops->find_mutable) {
      if (auto* value = ops->find_mutable(host.mutable_data(), key.ref().data()))
        return detail::any_ref_access::from_erased(element, value, true);
    }
    return detail::any_ref_access::from_erased(element, ops->find(host.data(), key.ref().data()),
                                               false);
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
            binding.can_get() && (!binding.can_borrow() || (storage && storage->ops.clone)),
            binding.can_borrow(),
            direct,
            (mut && binding.can_set_copy()) || (direct && storage && storage->ops.assign),
            (mut && binding.can_set_move()) || (direct && storage && storage->ops.move_assign)};
  }
  bool aliases_owner(const any& owner) const {
    // 宿主也可能是候选对象中的基类或成员子对象。
    return contains_host(owner, host.data());
  }
  const_any_ref borrow_const() const { return binding.borrow(host); }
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

result<key_step> key_step::copy(const any_ref& key) {
  if (!key)
    return unexpected{error{registration_errc::invalid_argument}};
  if (auto text = key.try_get<std::string_view>()) {
    struct text_key {
      base::string bytes;
      any value;
      explicit text_key(type native, std::string_view input) : bytes(input) {
        const std::string_view view{bytes};
        value = any::copy_from_raw(native, &view);
      }
    };
    auto saved = std::make_shared<text_key>(key.get_type(), *text);
    if (!saved->value)
      return unexpected{error{registration_errc::unsupported}};
    return key_step{std::shared_ptr<const any>{saved, &saved->value}};
  }
  const auto* scalar = detail::selected_binding<cap::scalar>(key.get_type());
  if (scalar && scalar->ops.string_borrows_input)
    return unexpected{error{registration_errc::unsupported}};
  auto copy = any::copy_from_raw(key.get_type(), key.data());
  if (!copy)
    return unexpected{error{registration_errc::unsupported}};
  return key_step{std::make_shared<any>(std::move(copy))};
}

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
  const detail::layer_call_guard guard{host.get_type()};
  if (!guard || !host.valid() || !sequence || (id && !identity))
    return {};
  auto element = sequence->data.element_type(host.get_type());
  if (!element || detail::type_access::registry_of(element) !=
                      detail::type_access::registry_of(host.get_type()))
    return {};
  if constexpr (!Mutable)
    host = detail::any_ref_access::from_erased(host.get_type(), host.data(), false);
  indexed_address address{host,  element, &sequence->ops, identity ? &identity->ops : nullptr,
                          index, id};
  if (sequence->ops.read_proxy)
    return locate(element, proxy_location{std::move(address)});
  return locate(element, located_element<indexed_address>{std::move(address)});
}

template <bool Mutable>
basic_value_ref<Mutable> basic_value_ref<Mutable>::owned_element(any_ref host, type_id actual) {
  constexpr auto access = Mutable ? cap::access::read_write : cap::access::read_only;
  auto owner = host.capability<cap::owned_object, access>();
  if (!owner)
    return {};
  auto element = owner->dynamic_type();
  if (!element || element.id() != actual)
    return {};
  return locate(element, located_element<owned_address<access>>{{host, *owner, element}});
}

template <bool Mutable>
basic_value_ref<Mutable> basic_value_ref<Mutable>::bound_mapped(
    any_ref host, const cap::capability_binding<cap::associative>* binding, const key_step& key) {
  const detail::layer_call_guard guard{host.get_type()};
  if (!guard || !binding || !host.valid() || !key.ref() ||
      !binding->data.key_type(host.get_type()).same_context_type(key.ref().get_type()))
    return {};
  auto element = binding->data.mapped_type(host.get_type());
  if (!element || detail::type_access::registry_of(element) !=
                      detail::type_access::registry_of(host.get_type()))
    return {};
  if constexpr (!Mutable)
    host = detail::any_ref_access::from_erased(host.get_type(), host.data(), false);
  return locate(element, located_element<mapped_address>{{host, element, &binding->ops, key}});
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
  const detail::layer_call_guard guard{host.get_type()};
  if (!guard || !binding || !host.valid() || index >= binding->data.count)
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

value_ref property_binding::bind(any_ref host) const { return value_ref::property(*this, host); }
const_value_ref property_binding::bind(const_any_ref host) const {
  return const_value_ref::property(*this, host);
}
} // namespace caors::meta
