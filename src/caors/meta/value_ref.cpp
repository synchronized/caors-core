// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/value/value_ref.h"
#include "caors/meta/cap/owned_object.h"
#include "caors/meta/cap/sequence/visit.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/value/key_step.h"
#include "detail/property_binding.h"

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

template <typename Ref> struct direct_location {
  Ref target;

  location_access access() const {
    const auto* storage = target.get_type().storage_ops();
    const auto* native = target.get_type().native_ops();
    const bool mut = target.writable();
    return {target.valid(),
            storage && storage->copy_construct,
            target.valid(),
            mut,
            mut && native && native->copy_assign,
            mut && native && native->move_assign};
  }
  bool aliases_owner(const any& owner) const { return contains_host(owner, target.data()); }
  const_any_ref borrow_const() const { return target; }
  any_ref borrow_mutable() const { return target; }
  result<any> read(memory_resource* r) const {
    return any::copy_from_raw(target.get_type(), target.data(), r);
  }
  result<void> write_copy(const const_any_ref& source) const {
    const auto* native = target.get_type().native_ops();
    return written(target.data() == source.data() ||
                   native->copy_assign(target.data(), source.data()));
  }
  result<void> write_move(any& source) const {
    const auto* native = target.get_type().native_ops();
    return written(native->move_assign(target.data(), source.data()));
  }
};

template <typename Ref> struct indexed_address {
  Ref host;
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

  template <bool Write> std::conditional_t<Write, any_ref, const_any_ref> current() const {
    auto at = position();
    if (!at)
      return {};
    if constexpr (Write) {
      auto* value =
          sequence->mutable_element ? sequence->mutable_element(host.data(), *at) : nullptr;
      return detail::any_ref_access::from_erased(element, value);
    } else {
      return detail::any_ref_access::from_erased(element, sequence->element(host.data(), *at));
    }
  }
};

template <typename Ref> struct proxy_location {
  indexed_address<Ref> address;

  location_access access() const {
    auto at = address.position();
    const bool available = at && *at < address.sequence->size(address.host.data());
    const bool writable = available && address.host.writable() && address.sequence->write_proxy;
    const auto* storage = address.element.storage_ops();
    return {available, available && storage && storage->copy_construct, false, false, writable,
            false};
  }
  const_any_ref borrow_const() const { return {}; }
  any_ref borrow_mutable() const { return {}; }
  bool aliases_owner(const any& owner) const { return contains_host(owner, address.host.data()); }
  result<any> read(memory_resource* resource) const {
    any copy;
    auto at = address.position();
    if (!at ||
        !cap::detail::visit_sequence_element(
            *address.sequence, address.host.data(), *at,
            [&](const void* p) { copy = any::copy_from_raw(address.element, p, resource); }) ||
        !copy)
      return unexpected{error{registration_errc::invalid_field}};
    return copy;
  }
  result<void> write_copy(const const_any_ref& source) const {
    auto at = address.position();
    return written(at && address.host.writable() && address.sequence->write_proxy &&
                   address.sequence->write_proxy(address.host.data(), *at, source.data()));
  }
  result<void> write_move(any& source) const { return write_copy(source.borrow_const()); }
};

template <typename Ref> struct optional_address {
  Ref host;
  type element;
  const cap::optional_ops* ops;

  template <bool Write> std::conditional_t<Write, any_ref, const_any_ref> current() const {
    const void* data = host.data();
    if (!data || !ops->has_value(data))
      return {};
    if constexpr (Write) {
      auto* value = ops->mutable_value ? ops->mutable_value(host.data()) : nullptr;
      return detail::any_ref_access::from_erased(element, value);
    } else {
      return detail::any_ref_access::from_erased(element, ops->value(data));
    }
  }
};

template <typename Ref> struct variant_address {
  Ref host;
  type element;
  const cap::variant_ops* ops;
  std::size_t index;
  template <bool Write> std::conditional_t<Write, any_ref, const_any_ref> current() const {
    if (!host.valid() || ops->index(host.data()) != index)
      return {};
    if constexpr (Write) {
      auto* value = ops->mutable_value ? ops->mutable_value(host.data(), index) : nullptr;
      return detail::any_ref_access::from_erased(element, value);
    } else {
      return detail::any_ref_access::from_erased(element, ops->value(host.data(), index));
    }
  }
};

template <cap::access A> struct owned_address {
  basic_any_ref<A> host;
  cap::owned_object_view<A> owner;
  type element;
  template <bool Write> std::conditional_t<Write, any_ref, const_any_ref> current() const {
    auto object = [&] {
      if constexpr (Write)
        return owner.object();
      else
        return owner.as_const().object();
    }();
    return element.same_context_type(object.get_type()) ? object : decltype(object){};
  }
};

template <typename Ref> struct mapped_address {
  Ref host;
  type element;
  const cap::associative_ops* ops;
  key_step key;

  template <bool Write> std::conditional_t<Write, any_ref, const_any_ref> current() const {
    if (!host.valid())
      return {};
    if constexpr (Write) {
      auto* value = ops->find_mutable ? ops->find_mutable(host.data(), key.ref().data()) : nullptr;
      return detail::any_ref_access::from_erased(element, value);
    } else {
      return detail::any_ref_access::from_erased(element, ops->find(host.data(), key.ref().data()));
    }
  }
};

template <typename Address> struct located_element {
  Address address;
  location_access access() const {
    if constexpr (std::is_same_v<decltype(address.host), any_ref>) {
      if (auto target = address.template current<true>())
        return direct_location<decltype(target)>{target}.access();
    }
    return direct_location<const_any_ref>{address.template current<false>()}.access();
  }
  const_any_ref borrow_const() const { return address.template current<false>(); }
  any_ref borrow_mutable() const { return address.template current<true>(); }
  bool aliases_owner(const any& owner) const {
    return contains_host(owner, address.host.data()) ||
           owner.data() == address.template current<false>().data();
  }
  result<any> read(memory_resource* r) const {
    return direct_location<const_any_ref>{address.template current<false>()}.read(r);
  }
  result<void> write_copy(const const_any_ref& source) const {
    auto target = address.template current<true>();
    if (!target.data())
      return written(false);
    return direct_location<decltype(target)>{target}.write_copy(source);
  }
  result<void> write_move(any& source) const {
    auto target = address.template current<true>();
    if (!target.data())
      return written(false);
    return direct_location<decltype(target)>{target}.write_move(source);
  }
};

} // namespace

result<key_step> key_step::copy(const const_any_ref& key) {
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
  const auto* scalar = cap::detail::selected_binding<cap::scalar>(key.get_type());
  if (scalar && scalar->ops.string_borrows_input)
    return unexpected{error{registration_errc::unsupported}};
  auto copy = any::copy_from_raw(key.get_type(), key.data());
  if (!copy)
    return unexpected{error{registration_errc::unsupported}};
  return key_step{std::make_shared<any>(std::move(copy))};
}

template <bool Mutable> basic_value_ref<Mutable> basic_value_ref<Mutable>::direct(host_ref object) {
  auto native = object.get_type();
  return locate(std::move(native), direct_location<decltype(object)>{std::move(object)});
}

value_ref property::bind(any_ref host) const {
  auto binding = detail::property_binding::compile(host.get_type(), *this);
  return binding ? binding->bind(host) : value_ref{};
}

const_value_ref property::bind(const_any_ref host) const {
  auto binding = detail::property_binding::compile(host.get_type(), *this);
  return binding ? binding->bind(host) : const_value_ref{};
}

template <bool Mutable>
basic_value_ref<Mutable> basic_value_ref<Mutable>::sequence_element(host_ref host,
                                                                    std::size_t index) {
  return bound_element(host, cap::detail::selected_binding<cap::sequence>(host.get_type()), nullptr,
                       index, {});
}

template <bool Mutable>
basic_value_ref<Mutable> basic_value_ref<Mutable>::identified_element(host_ref host,
                                                                      base::guid id) {
  if (!id)
    return {};
  return bound_element(host, cap::detail::selected_binding<cap::sequence>(host.get_type()),
                       cap::detail::selected_binding<cap::sequence_identity>(host.get_type()), 0,
                       id);
}

template <bool Mutable>
basic_value_ref<Mutable>
basic_value_ref<Mutable>::bound_element(host_ref host, const cap::binding<cap::sequence>* sequence,
                                        const cap::binding<cap::sequence_identity>* identity,
                                        std::size_t index, base::guid id) {
  if (!host.valid() || !sequence || (id && !identity))
    return {};
  auto element = sequence->data.element_type(host.get_type());
  if (!element || detail::type_access::registry_of(element) !=
                      detail::type_access::registry_of(host.get_type()))
    return {};
  indexed_address<host_ref> address{
      host, element, &sequence->ops, identity ? &identity->ops : nullptr, index, id};
  if (sequence->ops.read_proxy)
    return locate(element, proxy_location<host_ref>{std::move(address)});
  return locate(element, located_element<indexed_address<host_ref>>{std::move(address)});
}

template <bool Mutable>
basic_value_ref<Mutable> basic_value_ref<Mutable>::owned_element(host_ref host, type_id actual) {
  constexpr auto access = Mutable ? cap::access::read_write : cap::access::read_only;
  auto owner = host.template capability<cap::owned_object, access>();
  if (!owner)
    return {};
  auto element = owner->dynamic_type();
  if (!element || element.id() != actual)
    return {};
  return locate(element, located_element<owned_address<access>>{{host, *owner, element}});
}

template <bool Mutable>
basic_value_ref<Mutable>
basic_value_ref<Mutable>::bound_mapped(host_ref host, const cap::binding<cap::associative>* binding,
                                       const key_step& key) {
  if (!binding || !host.valid() || !key.ref() ||
      !binding->data.key_type(host.get_type()).same_context_type(key.ref().get_type()))
    return {};
  auto element = binding->data.mapped_type(host.get_type());
  if (!element || detail::type_access::registry_of(element) !=
                      detail::type_access::registry_of(host.get_type()))
    return {};
  return locate(element,
                located_element<mapped_address<host_ref>>{{host, element, &binding->ops, key}});
}

template <bool Mutable>
basic_value_ref<Mutable>
basic_value_ref<Mutable>::bound_optional(host_ref host,
                                         const cap::binding<cap::optional>* binding) {
  if (!binding || !host.valid())
    return {};
  const auto element = binding->data.value_type(host.get_type());
  if (!element || detail::type_access::registry_of(element) !=
                      detail::type_access::registry_of(host.get_type()))
    return {};
  return locate(element,
                located_element<optional_address<host_ref>>{{host, element, &binding->ops}});
}

template <bool Mutable>
basic_value_ref<Mutable>
basic_value_ref<Mutable>::bound_variant(host_ref host, const cap::binding<cap::variant>* binding,
                                        std::size_t index) {
  if (!binding || !host.valid() || index >= binding->data.count)
    return {};
  auto element = binding->data.alternative_type(host.get_type(), index);
  if (!element || detail::type_access::registry_of(element) !=
                      detail::type_access::registry_of(host.get_type()))
    return {};
  return locate(element,
                located_element<variant_address<host_ref>>{{host, element, &binding->ops, index}});
}

template class basic_value_ref<true>;
template class basic_value_ref<false>;

} // namespace caors::meta
