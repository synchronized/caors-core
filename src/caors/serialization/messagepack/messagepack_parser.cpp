// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/serialization/detail/scratch_memory.h"
#include "caors/serialization/error.h"
#include "caors/serialization/messagepack/value.h"
#include "messagepack_cursor.h"

namespace caors::serialization {
namespace {

// 先索引并校验完整输入，再构造拥有数据的不可变值。容器的直接子节点在索引中连续。
class indexed_input {
  using token = detail::mp::token;
  static constexpr std::size_t absent = SIZE_MAX;
  struct node {
    token item;
    std::size_t children = 0;
    bool named = false;
  };

public:
  explicit indexed_input(caors::memory::memory_resource* scratch)
      : nodes_(caors::memory::allocator<node>{scratch}) {}

  error open(std::span<const std::byte> bytes, messagepack::options options) {
    detail::mp::basic_cursor<false> input{
        bytes, options.max_string_size ? options.max_string_size : SIZE_MAX,
        options.max_container_size ? options.max_container_size : SIZE_MAX};
    struct pending {
      std::size_t parent;
      std::size_t next;
      std::size_t end;
    };
    caors::containers::vector<pending> levels{
        caors::memory::allocator<pending>{nodes_.get_allocator().resource()}};
    nodes_.resize(1);
    levels.push_back({absent, 0, 1});
    while (!levels.empty()) {
      auto& level = levels.back();
      if (level.next == level.end) {
        levels.pop_back();
        continue;
      }
      const auto index = level.next++;
      auto item = input.next();
      if (!item)
        return item.error();
      if (level.parent != absent) {
        auto& parent = nodes_[level.parent];
        if (parent.named && (index - parent.children) % 2 == 0 &&
            !std::holds_alternative<std::string_view>(*item))
          parent.named = false;
      }
      auto& current = nodes_[index];
      current.item = *item;
      const auto* map = std::get_if<detail::mp::map_header>(&*item);
      const auto* array = std::get_if<detail::mp::array_header>(&*item);
      if (!map && !array)
        continue;
      if (options.max_parse_depth && levels.size() > options.max_parse_depth)
        return errc::recursion_limit;
      const auto first = nodes_.size();
      const auto count = map ? 2 * map->count : array->count;
      if (count > nodes_.max_size() - first)
        return errc::invalid_argument;
      current.named = map != nullptr;
      current.children = first;
      nodes_.resize(first + count);
      levels.push_back({index, first, first + count});
    }
    if (!input.empty())
      return errc::invalid_argument;
    return {};
  }

  result<caors::value> materialize(std::size_t index) const {
    const auto& node = nodes_[index];
    auto* scratch = nodes_.get_allocator().resource();
    if (auto* array = std::get_if<detail::mp::array_header>(&node.item)) {
      caors::containers::vector<caors::sequence_element> elements{
          caors::memory::allocator<caors::sequence_element>{scratch}};
      elements.reserve(array->count);
      for (std::size_t i = 0; i < array->count; ++i) {
        auto element = materialize(node.children + i);
        if (!element)
          return unexpected{element.error()};
        elements.push_back({{}, std::move(*element)});
      }
      return caors::value::sequence(caors::sequence_mode::positional, elements);
    }
    if (auto* map = std::get_if<detail::mp::map_header>(&node.item)) {
      caors::containers::vector<caors::record_field> fields{
          caors::memory::allocator<caors::record_field>{scratch}};
      caors::containers::vector<caors::map_entry> entries{
          caors::memory::allocator<caors::map_entry>{scratch}};
      if (node.named)
        fields.reserve(map->count);
      else
        entries.reserve(map->count);
      for (std::size_t i = 0; i < map->count; ++i) {
        auto key = node.children + 2 * i;
        auto value = materialize(key + 1);
        if (!value)
          return unexpected{value.error()};
        if (node.named) {
          fields.push_back({containers::string{std::get<std::string_view>(nodes_[key].item)},
                            std::move(*value)});
        } else {
          auto decoded = materialize(key);
          if (!decoded)
            return unexpected{decoded.error()};
          entries.push_back({std::move(*decoded), std::move(*value)});
        }
      }
      return node.named ? caors::value::record({}, fields) : caors::value::map(entries);
    }
    return std::visit(
        [](const auto& scalar) -> value_result {
          if constexpr (std::same_as<std::remove_cvref_t<decltype(scalar)>, std::string_view>)
            return caors::value::text(scalar);
          else if constexpr (requires { caors::value{scalar}; })
            return caors::value{scalar};
          else
            return caors::value{};
        },
        node.item);
  }

private:
  caors::containers::vector<node> nodes_;
};

} // namespace

value_result messagepack::parse(std::span<const std::byte> bytes, messagepack::options options,
                                caors::memory::memory_resource* scratch_resource) {
  detail::scratch_memory_scope scope{scratch_resource};
  indexed_input input{scope.resource()};
  if (auto status = input.open(bytes, options); status.failed())
    return unexpected{status};
  return input.materialize(0);
}

} // namespace caors::serialization
