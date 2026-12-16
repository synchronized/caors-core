// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/model.h"
#include "caors/meta/cap/sequence/bulk_model.h"
#include "caors/meta/cap/sequence/traits.h"
#include "caors/meta/detail/type/resolve_native_type.h"

#include <cstddef>
#include <memory>
#include <type_traits>

namespace caors::meta::cap {

/** @brief 把原生序列 Traits 擦除并与所属注册代的元素描述绑定。 */
template <typename Traits>
  requires Traits::enabled
struct model<sequence, Traits> {
  using type = typename Traits::value_type;
  using element_type = typename Traits::element_type;

  [[nodiscard]] static std::size_t size(const void* storage) noexcept {
    if (storage == nullptr) {
      return 0;
    }

    return Traits::size(*static_cast<const type*>(storage));
  }

  [[nodiscard]] static const void* element(const void* storage, std::size_t index) noexcept {
    if (storage == nullptr) {
      return nullptr;
    }

    return Traits::element(*static_cast<const type*>(storage), index);
  }

  [[nodiscard]] static void* mutable_element(void* storage, std::size_t index) noexcept {
    if (storage == nullptr) {
      return nullptr;
    }

    return Traits::element(*static_cast<type*>(storage), index);
  }

  [[nodiscard]] static sequence_ops make_ops() {
    sequence_ops result{};
    result.size = &size;
    if constexpr (requires(const type& c) { Traits::read_proxy(c, std::size_t{}); }) {
      result.read_proxy = [](const void* storage, std::size_t index, void* context,
                             sequence_ops::element_visitor visit) {
        if (!storage || !visit || index >= size(storage))
          return false;
        const element_type value = Traits::read_proxy(*static_cast<const type*>(storage), index);
        visit(context, std::addressof(value));
        return true;
      };
      if constexpr (requires(type& c, const element_type& v) {
                      Traits::write_proxy(c, std::size_t{}, v);
                    })
        result.write_proxy = [](void* storage, std::size_t index, const void* value) {
          return storage && value && index < size(storage) &&
                 Traits::write_proxy(*static_cast<type*>(storage), index,
                                     *static_cast<const element_type*>(value));
        };
    } else {
      result.element = &element;
      if constexpr (requires(type& c) {
                      {
                        Traits::element(c, std::size_t{})
                      } -> detail::writable_element_pointer<element_type>;
                    })
        result.mutable_element = &mutable_element;
    }
    if constexpr (requires(type& c, element_type& e) { Traits::insert(c, std::size_t{}, e); })
      result.insert = [](void* host, std::size_t i, void* value) {
        return Traits::insert(*static_cast<type*>(host), i, *static_cast<element_type*>(value));
      };
    if constexpr (requires(type& c) { Traits::erase(c, std::size_t{}); })
      result.erase = [](void* host, std::size_t i) {
        return Traits::erase(*static_cast<type*>(host), i);
      };
    if constexpr (requires(type& c) { Traits::move(c, std::size_t{}, std::size_t{}); })
      result.move = [](void* host, std::size_t from, std::size_t to) {
        return Traits::move(*static_cast<type*>(host), from, to);
      };
    return result;
  }

  static binding<sequence> make() {
    sequence_data data{&detail::related_type<element_type>};
    if constexpr (requires { Traits::fixed_size; })
      data.fixed_extent = Traits::fixed_size;
    if constexpr (requires { Traits::owns_elements; })
      data.owns_elements = Traits::owns_elements;
    if constexpr (requires { Traits::complete_coverage; })
      data.complete_coverage = Traits::complete_coverage;
    if constexpr (requires { typename Traits::bulk_adapter; } &&
                  std::is_same_v<Traits, sequence_traits<type>>)
      data.select_bulk = [](const binding<sequence>& binding) {
        return detail::matches_model<sequence, Traits>(binding)
                   ? detail::sequence_bulk_for<Traits>()
                   : nullptr;
      };
    return {make_ops(), data};
  }
};
} // namespace caors::meta::cap
