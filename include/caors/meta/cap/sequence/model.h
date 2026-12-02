// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_MODEL_H_
#define CAORS_META_CAP_SEQUENCE_MODEL_H_

#include "caors/memory/resource.h"
#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/model.h"
#include "caors/meta/cap/sequence/contract.h"
#include "caors/meta/cap/sequence/traits.h"
#include "caors/meta/detail/builtin/ops.h"
#include "caors/meta/detail/type_view.h"
#include <ranges>

#include <cstddef>
#include <limits>
#include <memory>
#include <type_traits>

namespace caors::meta::cap {

/** @brief 把原生序列 Traits 擦除并与所属注册代的元素描述绑定。 */
template <typename Traits>
  requires Traits::enabled
struct capability_model<sequence, Traits> {
  using type = typename Traits::value_type;
  using element_type = typename Traits::element_type;

  static element_type& candidate_value(void* value) noexcept {
    return *static_cast<element_type*>(value);
  }

  [[nodiscard]] static meta::type get_value_type() noexcept {
    return meta::detail::make_type_view(runtime_type_of<element_type>(),
                                        meta::detail::static_type_record_ptr_of<element_type>());
  }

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

    return Traits::mutable_element(*static_cast<type*>(storage), index);
  }

  static void clear(void* storage) noexcept {
    if (storage != nullptr) {
      Traits::clear(*static_cast<type*>(storage));
    }
  }

  static bool resize(void* storage, std::size_t size, memory::memory_resource* resource) {
    if (storage == nullptr) {
      return false;
    }

    if constexpr (requires(type& values, std::size_t count,
                           memory::memory_resource* resize_resource) {
                    Traits::resize(values, count, resize_resource);
                  }) {
      return Traits::resize(*static_cast<type*>(storage), size, resource);
    } else {
      (void)resource;
      return Traits::resize(*static_cast<type*>(storage), size);
    }
  }

  static bool append(void* storage, const void* element) {
    if (storage == nullptr || element == nullptr) {
      return false;
    }

    return Traits::append(*static_cast<type*>(storage), *static_cast<const element_type*>(element));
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
      if constexpr (requires(type& c) { Traits::mutable_element(c, std::size_t{}); })
        result.mutable_element = &mutable_element;
    }
    if constexpr (requires(const type& c, bool (*visit)(const element_type&)) {
                    Traits::element(c, std::size_t{});
                    Traits::visit_elements(c, visit);
                  })
      result.walk_elements = [](const sequence_ops& ops, const void* host, std::size_t count,
                                void* context, sequence_ops::visit_fn visit) {
        if (ops.size != &size || ops.element != &element || ops.read_proxy)
          return sequence_ops::visit_by_index(ops, host, count, context, visit);
        return Traits::visit_elements(
            *static_cast<const type*>(host),
            [&](const element_type& value) { return visit(context, std::addressof(value)); });
      };
    if constexpr (requires(type& c) { Traits::clear(c); })
      result.clear = &clear;
    if constexpr (
        requires(type& c) { Traits::resize(c, std::size_t{}); } ||
        requires(type& c, memory::memory_resource* r) { Traits::resize(c, std::size_t{}, r); })
      result.resize = &resize;
    if constexpr (requires(type& c, const element_type& value) { Traits::append(c, value); })
      result.append = &append;

    if constexpr (requires { Traits::read_in_place; }) {
      result.read_in_place = Traits::read_in_place;
    }

    if constexpr (requires { Traits::can_read; }) {
      result.can_read = Traits::can_read;
    }

    if constexpr (requires { Traits::fixed_size; }) {
      result.fixed_size = Traits::fixed_size;
    }

    using adapter = Traits;
    if constexpr (requires { adapter::owns_elements; })
      result.owns_elements = adapter::owns_elements;
    if constexpr (requires { adapter::complete_coverage; })
      result.complete_coverage = adapter::complete_coverage;
    if constexpr (requires(type& target, std::span<void* const> elements) {
                    adapter::replace_elements(target,
                                              elements | std::views::transform(&candidate_value));
                  }) {
      result.replace_elements = [](void* target, std::span<void* const> elements) {
        return adapter::replace_elements(*static_cast<type*>(target),
                                         elements | std::views::transform(&candidate_value));
      };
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
    result.get_value_type = &get_value_type;
    return result;
  }

  static capability_binding<sequence> make() {
    return {make_ops(), {&detail::related_type<element_type>}};
  }
};
} // namespace caors::meta::cap

#endif
