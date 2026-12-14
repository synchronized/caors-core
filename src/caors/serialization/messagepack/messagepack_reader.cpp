// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../detail/guided_decode.h"
#include "caors/serialization/detail/field_reader.h"

#include "../plan/plan_set_data.h"
#include "caors/serialization/messagepack.h"
#include "messagepack_cursor.h"

#include <optional>
#include <variant>

namespace caors::serialization {
namespace {

error invalid_messagepack() noexcept { return errc::invalid_argument; }

using detail::mp::array_header;
using detail::mp::map_header;
using detail::mp::token;
using cursor = detail::mp::basic_cursor<false>;

// 仅供配置 Plan 顺序消费。字段名借用输入，未被 Plan 选中的字段在枚举下一项时跳过。
class config_input final : public field_reader {
public:
  config_input(std::span<const std::byte> bytes, const execution_options& options)
      : input_(bytes, options.max_string_bytes, options.max_container_items), length_(bytes.size()),
        depth_limit_(options.max_depth), remaining_(options.max_nodes),
        stack_(caors::memory::allocator<frame>{options.scratch_resource}) {}

  std::optional<std::size_t> error_offset() const noexcept { return error_offset_; }

  error start() {
    if (auto status = select(); status.failed())
      return status;
    if (!std::holds_alternative<map_header>(current_) &&
        !std::holds_alternative<array_header>(current_) && !input_.empty())
      return trailing_input();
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
  error read_string(containers::string& v) override {
    if (auto* text = std::get_if<std::string_view>(&current_)) {
      v.assign(*text);
      return {};
    }
    return errc::invalid_type;
  }
  error begin_object(std::size_t) override {
    auto* map = std::get_if<map_header>(&current_);
    if (!map)
      return errc::invalid_type;
    stack_.push_back({map->count});
    return {};
  }
  result<std::string_view> field_name_at(std::size_t index) const override {
    auto& frame = stack_.back();
    if (index == frame.index + 1 && frame.name) {
      if (auto status = skip_value(stack_.size() + 1); status.failed())
        return unexpected{status};
      ++frame.index;
      frame.name.reset();
    }
    if (index != frame.index)
      return unexpected{invalid_messagepack()};
    if (index == frame.count)
      return unexpected{error{errc::not_found}};
    if (!frame.name) {
      auto key = next_token();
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
    return next_token();
  }
  result<token> next_token() const {
    const auto begin = length_ - input_.remaining();
    auto item = input_.next();
    if (!item)
      error_offset_ = begin;
    return item;
  }
  error trailing_input() {
    error_offset_ = length_ - input_.remaining();
    return invalid_messagepack();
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
        if (auto status = skip_value(depth + 1); status.failed())
          return status;
    } else if (auto* map = std::get_if<map_header>(&*item)) {
      for (std::size_t i = 0; i < map->count; ++i) {
        if (auto status = skip_value(depth + 1); status.failed())
          return status;
        if (auto status = skip_value(depth + 1); status.failed())
          return status;
      }
    }
    return {};
  }
  error close() {
    if (stack_.back().count != stack_.back().index)
      return invalid_messagepack();
    stack_.pop_back();
    return stack_.empty() && !input_.empty() ? trailing_input() : error{};
  }
  mutable cursor input_;
  std::size_t length_;
  mutable std::optional<std::size_t> error_offset_;
  std::size_t depth_limit_;
  mutable std::size_t remaining_;
  mutable caors::containers::vector<frame> stack_;
  token current_;
};

} // namespace

result<std::unique_ptr<reader>, plan_error>
messagepack::open_reader(const plan& compiled, std::span<const std::byte> bytes,
                         execution_options options) {
  const detail::diagnostic_context context{compiled.root_type(), plan_phase::decode};
  if (bytes.size() > options.max_bytes)
    return context.fail(plan_error{std::make_error_code(std::errc::value_too_large)});
  if (options.max_depth > 256)
    return context.fail(plan_error{errc::invalid_argument});
  const auto& format = detail::format_plan::for_root(compiled);
  if (!format.direct_io) {
    detail::decode_segments path;
    auto v = detail::decode_document(format.schema, bytes, detail::format_limits(options), {&path});
    if (!v)
      return context.fail(plan_error{
          .cause = v.error().cause, .path = std::move(path), .offset = v.error().offset});
    return detail::format_plan::document(std::move(*v));
  }
  config_input input{bytes, options};
  if (auto status = input.start(); status.failed())
    return context.fail(plan_error{.cause = status, .offset = input.error_offset()});
  auto result = detail::format_plan::index(compiled, input, options);
  if (!result)
    result.error().offset = input.error_offset();
  return context.finish(std::move(result));
}

result<void, plan_error> messagepack::restore_into(const plan& compiled,
                                                   const meta::any_ref& target,
                                                   std::span<const std::byte> bytes,
                                                   execution_options options) {
  auto temporary = options;
  temporary.result_resource = options.scratch_resource;
  auto input = messagepack::open_reader(compiled, bytes, temporary);
  if (!input)
    return unexpected{std::move(input).error()};
  return compiled.restore_into(target, (*input)->root(), options);
}

} // namespace caors::serialization
