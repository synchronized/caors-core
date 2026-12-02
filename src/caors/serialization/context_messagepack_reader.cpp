// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/detail/operations.h"
#include "caors/serialization/detail/scratch_memory.h"
#include "caors/serialization/messagepack.h"
#include "detail/messagepack_cursor.h"
#include "detail/polymorphic.h"

namespace caors::serialization::detail {
namespace {

// 旧 context 允许按登记顺序查字段，Codec 也可随机访问元素。索引只借用输入，
// 同级节点连续，使嵌套容器不影响按下标定位；先验完整根值，再允许修改原生对象。
class indexed_input final : public reader {
  using token = mp::token;
  static constexpr std::size_t absent = SIZE_MAX;
  struct node {
    token item;
    std::size_t children = 0;
    bool named = false;
  };
  enum class position {
    root,
    object,
    field,
    array,
    element,
    dictionary,
    entry,
    key,
    value,
    payload
  };
  struct frame {
    position kind;
    std::size_t index;
  };

public:
  explicit indexed_input(memory_resource* scratch)
      : nodes_(allocator<node>{scratch}), stack_(allocator<frame>{scratch}) {}

  error open(std::span<const std::byte> bytes, messagepack_options options) {
    mp::basic_cursor<false> input{
        bytes, options.max_string_size ? options.max_string_size : SIZE_MAX,
        options.max_container_size ? options.max_container_size : SIZE_MAX};
    struct pending {
      std::size_t parent;
      std::size_t next;
      std::size_t end;
    };
    vector<pending> levels{allocator<pending>{nodes_.get_allocator().resource()}};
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
      const auto* map = std::get_if<mp::map_header>(&*item);
      const auto* array = std::get_if<mp::array_header>(&*item);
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
    stack_.push_back({position::root, 0});
    return {};
  }

  // 仅显式的旧 DOM 入口需要物化。键和值从输入复制到调用方的结果资源。
  variant materialize(std::size_t index, memory_resource* result) const {
    const auto& value = nodes_[index];
    if (auto* array = std::get_if<mp::array_header>(&value.item)) {
      variant::array_type elements{allocator<variant>{result}};
      elements.reserve(array->count);
      for (std::size_t i = 0; i < array->count; ++i)
        elements.push_back(materialize(value.children + i, result));
      return variant::array(std::move(elements));
    }
    if (auto* map = std::get_if<mp::map_header>(&value.item)) {
      if (value.named) {
        variant::object_type fields{allocator<meta::variant_member>{result}};
        fields.reserve(map->count);
        for (std::size_t i = 0; i < map->count; ++i) {
          const auto key = value.children + 2 * i;
          fields.push_back({string_name{std::get<std::string_view>(nodes_[key].item)}, 0,
                            materialize(key + 1, result)});
        }
        return variant::object(std::move(fields));
      }
      variant::dictionary_type entries{allocator<meta::variant_entry>{result}};
      entries.reserve(map->count);
      for (std::size_t i = 0; i < map->count; ++i) {
        const auto key = value.children + 2 * i;
        entries.push_back({materialize(key, result), materialize(key + 1, result)});
      }
      return variant::dictionary(std::move(entries));
    }
    return std::visit(
        [result](const auto& scalar) -> variant {
          if constexpr (requires { variant::from(scalar, result); })
            return variant::from(scalar, result);
          else
            return variant::null(result);
        },
        value.item);
  }

  format_features features() const noexcept override {
    // context Codec 可按旧后端声明的特性选择读取方式。
    return format_features::named_fields | format_features::numeric_fields |
           format_features::self_describing;
  }
  bool is_null() const noexcept override {
    return std::holds_alternative<std::monostate>(current().item);
  }
  error read_bool(bool& value) override { return scalar(value); }
  error read_i64(std::int64_t& value) override { return scalar(value); }
  error read_u64(std::uint64_t& value) override { return scalar(value); }
  error read_f64(double& value) override { return scalar(value); }
  error read_string(string& value) override {
    if (auto* text = std::get_if<std::string_view>(&current().item)) {
      value.assign(*text);
      return {};
    }
    return errc::invalid_type;
  }
  error begin_object(const type_schema&) override {
    return current().named ? enter(position::object, stack_.back().index)
                           : error{errc::invalid_argument};
  }
  result<std::string_view> field_name_at(std::size_t index) const override {
    if (!at(position::object) || index >= std::get<mp::map_header>(current().item).count)
      return unexpected{error{errc::not_found}};
    return std::get<std::string_view>(nodes_[current().children + 2 * index].item);
  }
  error begin_field(const field_schema& field) override {
    if (!at(position::object))
      return errc::invalid_argument;
    const auto name = field.serialized_name.empty() ? field.field_name : field.serialized_name;
    const auto member = find(name, field.legacy_serialized_name);
    return member == absent ? error{errc::not_found} : enter(position::field, member);
  }
  error begin_array(std::size_t& size) override {
    auto* array = std::get_if<mp::array_header>(&current().item);
    if (!array)
      return errc::invalid_argument;
    size = array->count;
    return enter(position::array, stack_.back().index);
  }
  error begin_element(std::size_t index) override {
    if (!at(position::array) || index >= std::get<mp::array_header>(current().item).count)
      return errc::invalid_argument;
    return enter(position::element, current().children + index);
  }
  error begin_dictionary(std::size_t& size) override {
    if (auto* array = std::get_if<mp::array_header>(&current().item))
      size = array->count;
    else if (auto* map = std::get_if<mp::map_header>(&current().item); map && !current().named)
      size = map->count;
    else
      return errc::invalid_argument;
    return enter(position::dictionary, stack_.back().index);
  }
  error begin_entry(std::size_t index) override {
    if (!at(position::dictionary))
      return errc::invalid_argument;
    if (auto* array = std::get_if<mp::array_header>(&current().item)) {
      if (index >= array->count)
        return errc::invalid_argument;
      const auto& pair = nodes_[current().children + index];
      const auto* header = std::get_if<mp::array_header>(&pair.item);
      if (!header || header->count != 2)
        return errc::invalid_argument;
      return enter(position::entry, pair.children);
    }
    if (index >= std::get<mp::map_header>(current().item).count)
      return errc::invalid_argument;
    return enter(position::entry, current().children + 2 * index);
  }
  error begin_key() override {
    return at(position::entry) ? enter(position::key, stack_.back().index)
                               : error{errc::invalid_argument};
  }
  error begin_value() override {
    return at(position::entry) ? enter(position::value, stack_.back().index + 1)
                               : error{errc::invalid_argument};
  }
  bool is_polymorphic_envelope(const context& ctx) const noexcept override {
    const auto type = find(polymorphic_type_field(ctx));
    return type != absent && std::holds_alternative<std::string_view>(nodes_[type].item) &&
           find(polymorphic_value_field(ctx)) != absent;
  }
  error read_polymorphic_type_guid(const context& ctx, type_guid& out) override {
    const auto type = find(polymorphic_type_field(ctx));
    if (type == absent)
      return errc::not_found;
    const auto* text = std::get_if<std::string_view>(&nodes_[type].item);
    if (!text)
      return errc::not_found;
    auto id = guid::parse(*text);
    if (!id || !type_guid{*id})
      return errc::invalid_type;
    out = type_guid{*id};
    return {};
  }
  error begin_polymorphic_value(const context& ctx) override {
    const auto value = find(polymorphic_value_field(ctx));
    return value == absent ? error{errc::not_found} : enter(position::payload, value);
  }
  error end_polymorphic_value() override { return leave(position::payload); }
  error end_object() override { return leave(position::object); }
  error end_field() override { return leave(position::field); }
  error end_array() override { return leave(position::array); }
  error end_element() override { return leave(position::element); }
  error end_dictionary() override { return leave(position::dictionary); }
  error end_entry() override { return leave(position::entry); }
  error end_key() override { return leave(position::key); }
  error end_value() override { return leave(position::value); }

private:
  const node& current() const noexcept { return nodes_[stack_.back().index]; }
  bool at(position kind) const noexcept { return stack_.back().kind == kind; }
  error enter(position kind, std::size_t index) {
    stack_.push_back({kind, index});
    return {};
  }
  error leave(position kind) {
    if (!at(kind))
      return errc::invalid_argument;
    stack_.pop_back();
    return {};
  }
  std::size_t find(string_name name, string_name alias = {}) const noexcept {
    if (current().named) {
      const auto size = std::get<mp::map_header>(current().item).count;
      for (std::size_t i = 0; i < size; ++i) {
        const auto key = current().children + 2 * i;
        const auto text = std::get<std::string_view>(nodes_[key].item);
        if ((!name.empty() && name == text) || (!alias.empty() && alias == text))
          return key + 1;
      }
    }
    return absent;
  }
  template <typename T> error scalar(T& value) const {
    if (auto* stored = std::get_if<T>(&current().item)) {
      value = *stored;
      return {};
    }
    return errc::invalid_type;
  }
  vector<node> nodes_;
  vector<frame> stack_;
};

} // namespace

error read_indexed_messagepack(const serialization::context& ctx, const meta::type& type,
                               void* target, std::span<const std::byte> bytes,
                               messagepack_options options) {
  scratch_memory_scope scope{ctx.effective_scratch_resource()};
  indexed_input input{scope.resource()};
  if (auto status = input.open(bytes, options))
    return status;
  if (!type.registered())
    return errc::missing_type;
  return deserialize(ctx, type, target, input);
}

} // namespace caors::serialization::detail

namespace caors::serialization {

variant_result parse_messagepack(std::span<const std::byte> bytes, messagepack_options options) {
  return parse_messagepack(bytes, options, nullptr, nullptr);
}

variant_result parse_messagepack(std::span<const std::byte> bytes, messagepack_options options,
                                 memory_resource* result_resource) {
  return parse_messagepack(bytes, options, result_resource, nullptr);
}

variant_result parse_messagepack(std::span<const std::byte> bytes, messagepack_options options,
                                 memory_resource* result_resource,
                                 memory_resource* scratch_resource) {
  memory_resource* resolved_scratch =
      scratch_resource != nullptr ? scratch_resource : &memory::library_temporary_resource();
  std::optional<memory::stack_scope> scratch_scope;
  if (auto* stack = dynamic_cast<memory::stack_resource*>(resolved_scratch);
      stack && (!result_resource || !stack->is_equal(*result_resource))) {
    scratch_scope.emplace(*stack);
  }
  detail::indexed_input input{resolved_scratch};
  if (auto status = input.open(bytes, options))
    return unexpected{status};
  return input.materialize(0, result_resource ? result_resource : get_default_memory_resource());
}

} // namespace caors::serialization
