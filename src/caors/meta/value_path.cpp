// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/value/value_path.h"

#include "caors/meta/cap/associative.h"
#include "caors/meta/cap/optional.h"
#include "caors/meta/cap/owned_object.h"
#include "caors/meta/cap/sequence_identity.h"
#include "caors/meta/cap/variant.h"

#include "caors/meta/property.h"
#include "caors/meta/registry_ref.h"

#include <forward_list>

namespace caors::meta {
namespace detail {
struct value_path_access {
  static bool aliases(const value_ref& location, const any& owner) {
    return location.ops_->aliases_owner(location.storage_.data(), owner);
  }
  static result<void> install(const value_ref& location, any& source) {
    return location.install(source);
  }
};
}
namespace {

template <cap::access A> using location = basic_value_ref<A == cap::access::read_write>;

template <cap::access A>
location<A> next_location(const registry_ref& registry, basic_any_ref<A> host,
                          const value_step& step) {
  using ref = location<A>;
  return std::visit(
      [&](const auto& part) -> ref {
        using step_type = std::remove_cvref_t<decltype(part)>;
        if constexpr (std::same_as<step_type, property_step>) {
          if (!registry.owns(host.get_type()))
            return {};
          const auto member = host.get_type().find_property(part.name, member_search::include_bases);
          if constexpr (A == cap::access::read_write)
            return member.bind(host);
          else
            return member.bind(host.as_const());
        } else if constexpr (std::same_as<step_type, index_step>) {
          auto sequence = host.template capability<cap::sequence, A>();
          return sequence ? sequence->at(part.index) : ref{};
        } else if constexpr (std::same_as<step_type, identity_step>) {
          auto sequence = host.template capability<cap::sequence_identity, A>();
          return sequence ? sequence->find(part.identity) : ref{};
        } else if constexpr (std::same_as<step_type, key_step>) {
          auto map = host.template capability<cap::associative, A>();
          return map ? map->find(part) : ref{};
        } else if constexpr (std::same_as<step_type, optional_step>) {
          auto optional = host.template capability<cap::optional, A>();
          return optional ? optional->value() : ref{};
        } else if constexpr (std::same_as<step_type, variant_step>) {
          auto variant = host.template capability<cap::variant, A>();
          return variant ? variant->alternative(part.index) : ref{};
        } else {
          auto owner = host.template capability<cap::owned_object, A>();
          return owner ? owner->locate(part.actual_type) : ref{};
        }
      },
      step);
}

template <cap::access A> struct path_frame {
  location<A> parent;
  any candidate;
};

// 祖先的内联 Any 地址必须稳定；子对象的析构也可能访问仍活着的祖先。
template <cap::access A> struct frames {
  std::forward_list<path_frame<A>, memory::allocator<path_frame<A>>> nodes;
  explicit frames(caors::memory::memory_resource* resource) : nodes(memory::allocator<path_frame<A>>{resource}) {}
  ~frames() {
    while (!nodes.empty())
      nodes.pop_front();
  }
};

template <cap::access A>
result<location<A>> descend(const registry_ref& registry,
                            std::type_identity_t<basic_any_ref<A>> root,
                            std::span<const value_step> path, frames<A>* keep_alive,
                            caors::memory::memory_resource* resource, const any* source = nullptr) {
  if (!root || !registry.owns(root.get_type()))
    return unexpected{error{registration_errc::invalid_type}};
  auto current = location<A>::direct(root);
  for (const auto& step : path) {
    basic_any_ref<A> host;
    bool borrow;
    if constexpr (A == cap::access::read_write) {
      if (source && detail::value_path_access::aliases(current, *source))
        return unexpected{error{registration_errc::invalid_argument}};
      borrow = current.borrowable();
      if (borrow)
        host = current.try_borrow();
      else if (!current.writable())
        return unexpected{error{registration_errc::invalid_field}};
    } else {
      borrow = current.const_borrowable();
      if (borrow)
        host = current.try_borrow_const();
    }
    if (!borrow) {
      if (!keep_alive)
        return unexpected{error{registration_errc::invalid_field}};
      auto value = current.read(resource);
      if (!value)
        return unexpected{value.error()};
      auto& frame = keep_alive->nodes.emplace_front(std::move(current), std::move(*value));
      if constexpr (A == cap::access::read_write)
        host = frame.candidate.borrow();
      else
        host = frame.candidate.borrow_const();
    }
    if (!host)
      return unexpected{error{registration_errc::invalid_field}};
    current = next_location<A>(registry, host, step);
    if (!current.available())
      return unexpected{error{registration_errc::not_found}};
  }
  return current;
}

} // namespace

template <cap::access A>
result<location<A>> resolve_path(const registry_ref& registry,
                                 std::type_identity_t<basic_any_ref<A>> root,
                                 std::span<const value_step> path) {
  return descend<A>(registry, root, path, nullptr, nullptr);
}

template CAORS_API result<value_ref>
resolve_path<cap::access::read_write>(const registry_ref&, any_ref, std::span<const value_step>);
template CAORS_API result<const_value_ref>
resolve_path<cap::access::read_only>(const registry_ref&, const_any_ref,
                                     std::span<const value_step>);

result<any> read_path(const registry_ref& registry, const_any_ref root,
                      std::span<const value_step> path, caors::memory::memory_resource* resource) {
  constexpr auto access = cap::access::read_only;
  frames<access> stack{resource};
  auto leaf = descend<access>(registry, root, path, &stack, resource);
  if (!leaf)
    return unexpected{leaf.error()};
  return leaf->read(resource);
}

result<void> detail::edit_path(const registry_ref& registry, any_ref root,
                               std::span<const value_step> path, path_leaf_edit edit,
                               const any* source_owner, caors::memory::memory_resource* resource) {
  constexpr auto access = cap::access::read_write;
  frames<access> stack{resource};
  auto leaf = descend<access>(registry, root, path, &stack, resource, source_owner);
  if (!leaf)
    return unexpected{leaf.error()};
  auto edited = edit(*leaf);
  if (!edited)
    return edited;
  // 每次先安装最内层，setter 失败时其外层候选直接析构。
  while (!stack.nodes.empty()) {
    auto& frame = stack.nodes.front();
    auto installed = frame.parent.set(std::move(frame.candidate));
    if (!installed)
      return installed;
    stack.nodes.pop_front();
  }
  return {};
}

result<void> set_path(const registry_ref& registry, any_ref root, std::span<const value_step> path,
                      const_any_ref source, caors::memory::memory_resource* resource) {
  if (!registry.owns(source.get_type()))
    return unexpected{error{registration_errc::invalid_type}};
  auto install = [&](const value_ref& leaf) { return leaf.set(source); };
  detail::path_leaf_edit callback;
  callback.connect(install);
  return detail::edit_path(registry, root, path, callback, nullptr, resource);
}

result<void> set_path(const registry_ref& registry, any_ref root, std::span<const value_step> path,
                      any&& source, caors::memory::memory_resource* resource) {
  if (!registry.owns(source.get_type()))
    return unexpected{error{registration_errc::invalid_type}};
  auto install = [&](const value_ref& leaf) {
    return detail::value_path_access::install(leaf, source);
  };
  detail::path_leaf_edit callback;
  callback.connect(install);
  auto installed = detail::edit_path(registry, root, path, callback, &source, resource);
  if (installed)
    source.reset();
  return installed;
}
} // namespace caors::meta
