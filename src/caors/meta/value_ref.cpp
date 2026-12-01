// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/value/value_ref.h"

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
    const auto address = reinterpret_cast<std::uintptr_t>(host.data());
    const auto start = reinterpret_cast<std::uintptr_t>(owner.data());
    return address >= start && address - start < owner.size();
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

template class basic_value_ref<true>;
template class basic_value_ref<false>;

} // namespace caors::meta
