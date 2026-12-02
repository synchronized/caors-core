// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/operations.h"

#include "caors/memory/stack.h"
#include "caors/serialization/value_messagepack.h"
#include "detail/messagepack_cursor.h"
#include "detail/plan_set_data.h"

#include <bit>
#include <optional>
#include <type_traits>
#include <variant>

namespace caors::serialization {
namespace {

error invalid_messagepack() noexcept { return errc::invalid_argument; }

using detail::mp::array_header;
using detail::mp::map_header;
using detail::mp::token;
using cursor = detail::mp::basic_cursor<false>;

class parser {
public:
  parser(std::span<const std::byte> bytes, messagepack_options options,
         memory_resource* result_resource, memory_resource* scratch_resource)
      : input_(bytes, options.max_string_size ? options.max_string_size : SIZE_MAX,
               options.max_container_size ? options.max_container_size : SIZE_MAX),
        options_(options),
        result_resource_(result_resource ? result_resource : get_default_memory_resource()),
        scratch_resource_(scratch_resource) {}

  variant_result parse() {
    auto result = parse_value(0);
    if (result && !input_.empty())
      return unexpected{invalid_messagepack()};
    return result;
  }

private:
  bool valid_depth(std::uint32_t depth) const noexcept {
    return options_.max_parse_depth == 0 || depth <= options_.max_parse_depth;
  }
  [[nodiscard]] variant_result parse_array(std::size_t size, std::uint32_t depth) {
    if (!valid_depth(depth)) {
      return caors::unexpected{caors::error{errc::recursion_limit}};
    }
    variant::array_type values{variant::array_type::allocator_type{result_resource_}};
    values.reserve(size);
    for (std::size_t index = 0; index < size; ++index) {
      variant_result element = parse_value(depth);
      if (element.failed()) {
        return element;
      }
      values.push_back(*std::move(element));
    }
    return variant::array(std::move(values));
  }

  [[nodiscard]] variant_result parse_map(std::size_t size, std::uint32_t depth) {
    if (!valid_depth(depth)) {
      return caors::unexpected{caors::error{errc::recursion_limit}};
    }

    variant::dictionary_type entries{variant::dictionary_type::allocator_type{scratch_resource_}};
    entries.reserve(size);
    bool all_string_keys = true;
    for (std::size_t index = 0; index < size; ++index) {
      variant_result key = parse_value(depth);
      if (key.failed()) {
        return key;
      }
      variant_result value = parse_value(depth);
      if (value.failed()) {
        return value;
      }
      all_string_keys = all_string_keys && key->is_string();
      entries.push_back({*std::move(key), *std::move(value)});
    }

    if (!all_string_keys) {
      variant::dictionary_type result_entries{
          variant::dictionary_type::allocator_type{result_resource_}};
      result_entries.reserve(entries.size());
      for (meta::variant_entry& entry : entries) {
        result_entries.push_back({std::move(entry.key), std::move(entry.value)});
      }
      return variant::dictionary(std::move(result_entries));
    }

    variant::object_type members{variant::object_type::allocator_type{result_resource_}};
    members.reserve(entries.size());
    for (meta::variant_entry& entry : entries) {
      const string& key = entry.key.as_string();
      members.push_back(
          {string_name{std::string_view{key.data(), key.size()}}, 0, std::move(entry.value)});
    }
    return variant::object(std::move(members));
  }

  [[nodiscard]] variant_result parse_value(std::uint32_t parent_depth) {
    auto item = input_.next();
    if (!item)
      return unexpected{item.error()};
    return std::visit(
        [&](auto payload) -> variant_result {
          using T = decltype(payload);
          if constexpr (std::same_as<T, map_header>)
            return parse_map(payload.count, parent_depth + 1);
          else if constexpr (std::same_as<T, array_header>)
            return parse_array(payload.count, parent_depth + 1);
          else if constexpr (std::same_as<T, std::monostate>)
            return variant::null(result_resource_);
          else
            return variant::from(payload, result_resource_);
        },
        *item);
  }
  cursor input_;
  messagepack_options options_;
  memory_resource* result_resource_ = nullptr;
  memory_resource* scratch_resource_ = nullptr;
};

// 仅供配置 Plan 顺序消费。字段名借用输入，未被 Plan 选中的字段在枚举下一项时跳过。
class config_input final : public reader {
public:
  config_input(std::span<const std::byte> bytes, const execution_options& options)
      : input_(bytes, options.max_string_bytes, options.max_container_items),
        depth_limit_(options.max_depth), remaining_(options.max_nodes),
        stack_(allocator<frame>{options.scratch_resource}) {}

  error start() {
    if (auto status = select())
      return status;
    if (!std::holds_alternative<map_header>(current_) &&
        !std::holds_alternative<array_header>(current_) && !input_.empty())
      return invalid_messagepack();
    return {};
  }
  format_features features() const noexcept override {
    return format_features::named_fields | format_features::ordered_fields;
  }
  bool is_null() const noexcept override {
    return std::holds_alternative<std::monostate>(current_);
  }
  error read_bool(bool& v) override { return scalar(v); }
  error read_i64(std::int64_t& v) override { return scalar(v); }
  error read_u64(std::uint64_t& v) override { return scalar(v); }
  error read_f64(double& v) override { return scalar(v); }
  error read_string(string& v) override {
    if (auto* text = std::get_if<std::string_view>(&current_)) {
      v.assign(*text);
      return {};
    }
    return errc::invalid_type;
  }
  error begin_object(const type_schema&) override {
    auto* map = std::get_if<map_header>(&current_);
    if (!map)
      return errc::invalid_type;
    stack_.push_back({map->count});
    return {};
  }
  result<std::string_view> field_name_at(std::size_t index) const override {
    auto& frame = stack_.back();
    if (index == frame.index + 1 && frame.name) {
      if (auto status = skip_value(stack_.size() + 1))
        return unexpected{status};
      ++frame.index;
      frame.name.reset();
    }
    if (index != frame.index)
      return unexpected{invalid_messagepack()};
    if (index == frame.count)
      return unexpected{error{errc::not_found}};
    if (!frame.name) {
      auto key = input_.next();
      if (!key)
        return unexpected{key.error()};
      auto* text = std::get_if<std::string_view>(&*key);
      if (!text)
        return unexpected{error{errc::invalid_field}};
      frame.name = *text;
    }
    return *frame.name;
  }
  error begin_field(const field_schema& field) override {
    if (stack_.back().name != field.field_name.view())
      return invalid_messagepack();
    return select();
  }
  error end_field() override {
    stack_.back().name.reset();
    ++stack_.back().index;
    return {};
  }
  error begin_array(std::size_t& size) override {
    auto* array = std::get_if<array_header>(&current_);
    if (!array)
      return errc::invalid_type;
    size = array->count;
    stack_.push_back({size});
    return {};
  }
  error begin_element(std::size_t index) override {
    if (index != stack_.back().index || index >= stack_.back().count)
      return invalid_messagepack();
    return select();
  }
  error end_element() override {
    ++stack_.back().index;
    return {};
  }
  error end_object() override { return close(); }
  error end_array() override { return close(); }

private:
  struct frame {
    std::size_t count;
    std::size_t index = 0;
    std::optional<std::string_view> name{};
  };
  template <typename T> error scalar(T& out) const {
    if (const auto* p = std::get_if<T>(&current_)) {
      out = *p;
      return {};
    }
    return errc::invalid_type;
  }
  result<token> take(std::size_t depth) const {
    if (depth > depth_limit_)
      return unexpected{error{errc::recursion_limit}};
    if (!remaining_)
      return unexpected{error{std::make_error_code(std::errc::value_too_large)}};
    --remaining_;
    return input_.next();
  }
  error select() {
    auto item = take(stack_.size() + 1);
    if (!item)
      return item.error();
    current_ = *item;
    return {};
  }
  error skip_value(std::size_t depth) const {
    auto item = take(depth);
    if (!item)
      return item.error();
    if (auto* array = std::get_if<array_header>(&*item)) {
      for (std::size_t i = 0; i < array->count; ++i)
        if (auto status = skip_value(depth + 1))
          return status;
    } else if (auto* map = std::get_if<map_header>(&*item)) {
      for (std::size_t i = 0; i < map->count; ++i) {
        if (auto status = skip_value(depth + 1))
          return status;
        if (auto status = skip_value(depth + 1))
          return status;
      }
    }
    return {};
  }
  error close() {
    if (stack_.back().count != stack_.back().index)
      return invalid_messagepack();
    stack_.pop_back();
    return stack_.empty() && !input_.empty() ? invalid_messagepack() : error{};
  }
  mutable cursor input_;
  std::size_t depth_limit_;
  mutable std::size_t remaining_;
  mutable vector<frame> stack_;
  token current_;
};

} // namespace

result<void, plan_error> read_messagepack_from(const plan& compiled, const meta::any_ref& target,
                                               std::span<const std::byte> bytes,
                                               execution_options options) {
  if (bytes.size() > options.max_bytes)
    return unexpected{plan_error{std::make_error_code(std::errc::value_too_large)}};
  if (options.max_depth > 256)
    return unexpected{plan_error{errc::invalid_argument}};
  const auto& format = detail::format_plan::for_root(compiled);
  if (!format.direct_io) {
    auto v = decode_value_messagepack(format.schema, bytes, detail::format_limits(options));
    if (!v)
      return unexpected{plan_error{v.error().cause}};
    return compiled.restore_into(target, *v, options);
  }
  config_input input{bytes, options};
  if (auto status = input.start())
    return unexpected{plan_error{status}};
  return compiled.restore_into(target, input, options);
}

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
  return parser{bytes, options, result_resource, resolved_scratch}.parse();
}

} // namespace caors::serialization
