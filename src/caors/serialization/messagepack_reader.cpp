// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/operations.h"

#include "caors/memory/stack.h"
#include "detail/utf8.h"

#include <bit>
#include <optional>
#include <type_traits>
#include <variant>

namespace caors::serialization {
namespace {

error invalid_messagepack() noexcept { return errc::invalid_argument; }

struct array_header {
  std::size_t count;
};
struct map_header {
  std::size_t count;
};
using token = std::variant<std::monostate, bool, std::uint64_t, std::int64_t, double,
                           std::string_view, array_header, map_header>;

// 游标只解码一个标记及其直接载荷，字符串借用输入。两条读取路径共用边界检查和字节序。
class cursor {
public:
  explicit cursor(std::span<const std::byte> bytes, std::size_t strings, std::size_t items)
      : bytes_(bytes), strings_(strings), items_(items) {}
  bool empty() const noexcept { return bytes_.empty(); }
  result<token> next() {
    if (bytes_.empty())
      return unexpected{invalid_messagepack()};
    const auto marker = std::to_integer<std::uint8_t>(bytes_.front());
    bytes_ = bytes_.subspan(1);
    if (marker <= 0x7f)
      return token{std::uint64_t{marker}};
    if (marker >= 0xe0)
      return token{static_cast<std::int64_t>(static_cast<std::int8_t>(marker))};
    if ((marker & 0xf0) == 0x80)
      return container(true, marker & 0xf);
    if ((marker & 0xf0) == 0x90)
      return container(false, marker & 0xf);
    if ((marker & 0xe0) == 0xa0)
      return string_value(marker & 0x1f);
    switch (marker) {
    case 0xc0:
      return token{};
    case 0xc2:
    case 0xc3:
      return token{marker == 0xc3};
    case 0xc1:
      return unexpected{invalid_messagepack()};
    case 0xca:
      return number<float, double>();
    case 0xcb:
      return number<double, double>();
    case 0xcc:
      return number<std::uint8_t, std::uint64_t>();
    case 0xcd:
      return number<std::uint16_t, std::uint64_t>();
    case 0xce:
      return number<std::uint32_t, std::uint64_t>();
    case 0xcf:
      return number<std::uint64_t, std::uint64_t>();
    case 0xd0:
      return number<std::int8_t, std::int64_t>();
    case 0xd1:
      return number<std::int16_t, std::int64_t>();
    case 0xd2:
      return number<std::int32_t, std::int64_t>();
    case 0xd3:
      return number<std::int64_t, std::int64_t>();
    case 0xd9:
      return sized<std::uint8_t>(kind::string);
    case 0xda:
      return sized<std::uint16_t>(kind::string);
    case 0xdb:
      return sized<std::uint32_t>(kind::string);
    case 0xdc:
      return sized<std::uint16_t>(kind::array);
    case 0xdd:
      return sized<std::uint32_t>(kind::array);
    case 0xde:
      return sized<std::uint16_t>(kind::map);
    case 0xdf:
      return sized<std::uint32_t>(kind::map);
    default:
      return unexpected{error{errc::unsupported}};
    }
  }

private:
  enum class kind { string, array, map };

  template <typename T> result<T> word() {
    if (sizeof(T) > bytes_.size())
      return unexpected{invalid_messagepack()};
    std::uint64_t bits{};
    for (auto byte : bytes_.first(sizeof(T)))
      bits = (bits << 8) | std::to_integer<std::uint8_t>(byte);
    bytes_ = bytes_.subspan(sizeof(T));
    // 先按大端合成等宽的无符号字，再解释补码或 IEEE 浮点位模式。
    if constexpr (std::is_floating_point_v<T>) {
      using word_type = std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint64_t>;
      return std::bit_cast<T>(static_cast<word_type>(bits));
    } else {
      return std::bit_cast<T>(static_cast<std::make_unsigned_t<T>>(bits));
    }
  }
  template <typename Stored, typename Native> result<token> number() {
    auto n = word<Stored>();
    if (!n)
      return unexpected{n.error()};
    return token{static_cast<Native>(*n)};
  }
  template <typename T> result<token> sized(kind k) {
    auto n = word<T>();
    if (!n)
      return unexpected{n.error()};
    return k == kind::string ? string_value(*n) : container(k == kind::map, *n);
  }
  result<token> string_value(std::size_t n) {
    if (n > strings_ || n > bytes_.size())
      return unexpected{invalid_messagepack()};
    std::string_view text{reinterpret_cast<const char*>(bytes_.data()), n};
    if (!detail::is_valid_utf8(text))
      return unexpected{invalid_messagepack()};
    bytes_ = bytes_.subspan(n);
    return token{text};
  }
  result<token> container(bool map, std::size_t n) const {
    if (n > items_ || n > bytes_.size() / (map ? 2U : 1U))
      return unexpected{invalid_messagepack()};
    return map ? token{map_header{n}} : token{array_header{n}};
  }
  std::span<const std::byte> bytes_;
  std::size_t strings_;
  std::size_t items_;
};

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
  if (options.max_depth > 256)
    return unexpected{plan_error{errc::invalid_argument}};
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
