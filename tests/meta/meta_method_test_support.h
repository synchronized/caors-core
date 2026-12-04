// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/argument_conversion.h"
#include "caors/meta/error.h"
#include "meta_property_test_support.h"

#include "caors/meta/detail/method_record.h"

namespace caors::tests::meta_method {

using namespace test_meta;

struct method_actor {
  int value = 0;

  void add(int amount) { value += amount; }

  void add_to(int& target) { target += value; }

  [[nodiscard]] int score() const { return value * 2; }
};

struct wide_method_member_payload {
  std::array<std::byte, sizeof(void*) * 8U> bytes{};

  friend bool operator==(const wide_method_member_payload& lhs,
                         const wide_method_member_payload& rhs) noexcept = default;
};

[[nodiscard]] inline bool
dummy_method_wrapper_invoke(void*, caors::meta::detail::method_request_kind,
                            caors::meta::detail::request_payload) noexcept {
  return false;
}

struct duplicate_method_actor {
  void first() {}
  void second() {}
};

struct overloaded_method_actor {
  int value = 0;

  void update(int amount) { value += amount; }
  void update(float amount) { value += static_cast<int>(amount); }
  [[nodiscard]] int update() const { return value; }
};

struct const_context_overload_actor {
  int value = 0;

  int read() {
    value = 1;
    return value;
  }

  int read() const { return value + 10; }
};

struct rvalue_method_actor {
  int value = 0;

  void take(int&& amount) { value = amount; }
};

struct invoke_result_actor {
  int value = 0;

  void set(int next) { value = next; }
  int score() const { return value * 3; }
  int& ref() { return value; }
  const int& cref() const { return value; }
};

struct default_argument_actor {
  int value = 0;

  int add(int left, int right) {
    value = left + right;
    return value;
  }
};

struct default_argument_mismatch_actor {
  int add(int left, int right) { return left + right; }
};

struct named_argument_actor {
  int value = 0;

  int add(int left, int right) {
    value = left + right;
    return value;
  }
};

struct named_default_argument_actor {
  int value = 0;

  int add(int left, int right, int scale) {
    value = (left + right) * scale;
    return value;
  }
};

struct named_default_conversion_actor {
  int value = 0;

  int add(int left, int right, int scale) {
    value = (left + right) * scale;
    return value;
  }
};

struct default_argument_overload_actor {
  int value = 0;

  int choose(int input) { return input; }
  int choose(int input, int amount) { return input + amount; }
};

struct move_only_return_value {
  explicit move_only_return_value(int input) : value(input) {}
  move_only_return_value(const move_only_return_value&) = delete;
  move_only_return_value& operator=(const move_only_return_value&) = delete;
  move_only_return_value(move_only_return_value&& other) noexcept : value(other.value) {
    other.value = 0;
  }
  move_only_return_value& operator=(move_only_return_value&& other) noexcept {
    value = other.value;
    other.value = 0;
    return *this;
  }

  int value = 0;
};

struct move_only_return_actor {
  move_only_return_value make(int value) { return move_only_return_value{value}; }
};

struct immovable_return_value {
  explicit immovable_return_value(int input) : value(input) {}
  immovable_return_value(const immovable_return_value&) = delete;
  immovable_return_value& operator=(const immovable_return_value&) = delete;
  immovable_return_value(immovable_return_value&&) = delete;
  immovable_return_value& operator=(immovable_return_value&&) = delete;

  int value = 0;
};

struct immovable_return_actor {
  immovable_return_value make(int value) { return immovable_return_value{value}; }
};

struct numeric_conversion_actor {
  int value = 0;

  int take_i64(long long input) {
    value = static_cast<int>(input);
    return value;
  }

  int take_double(double input) {
    value = static_cast<int>(input * 2.0);
    return value;
  }
};

struct numeric_narrowing_actor {
  int value = 0;

  int take_i64(long long input) {
    value = static_cast<int>(input);
    return value;
  }
};

struct numeric_conversion_overload_actor {
  int value = 0;

  int select(int input) {
    value = input;
    return value;
  }

  int select(long long input) {
    value = static_cast<int>(input + 10);
    return value;
  }
};

struct numeric_conversion_ambiguous_actor {
  int select(long long input) { return static_cast<int>(input); }
  int select(double input) { return static_cast<int>(input); }
};

struct string_parse_conversion_actor {
  int value = 0;

  int take_int(int input) {
    value = input;
    return value;
  }

  int take_bool(bool input) {
    value = input ? 1 : 0;
    return value;
  }

  int take_double(double input) {
    value = static_cast<int>(input * 2.0);
    return value;
  }
};

enum class string_parse_state {
  idle = 1,
  running = 2,
};

struct string_parse_extended_actor {
  caors::base::string_name label{};
  caors::guid guid{};
  caors::guid type{};
  string_parse_state state = string_parse_state::idle;

  int take_label(caors::base::string_name input) {
    label = input;
    return label == caors::base::string_name{"runtime.label"} ? 1 : 0;
  }

  int take_guid(caors::guid input) {
    guid = input;
    return guid ? 1 : 0;
  }

  int take_type_guid(caors::guid input) {
    type = input;
    return type ? 1 : 0;
  }

  int take_state(string_parse_state input) {
    state = input;
    return input == string_parse_state::running ? 2 : 1;
  }
};

struct string_parse_ambiguous_actor {
  int select(int input) { return input; }
  int select(bool input) { return input ? 1 : 0; }
};

struct custom_argument_value {
  int value = 0;
};

struct custom_argument_conversion_actor {
  int value = 0;

  int take(int input) {
    value = input;
    return value;
  }
};

[[nodiscard]] inline bool custom_argument_value_can_convert(caors::meta::type target) noexcept {
  return target && target.id() == caors::meta::resolve<int>().id();
}

[[nodiscard]] inline caors::meta::any
custom_argument_value_convert(const caors::meta::argument& source, caors::meta::type target) {
  if (!custom_argument_value_can_convert(target)) {
    return {};
  }

  const custom_argument_value* value = source.try_get<custom_argument_value>();
  return value != nullptr ? caors::any::copy_from_raw(target, &value->value) : caors::any{};
}

inline const caors::meta::cap::argument_conversion_ops custom_argument_value_conversion{
    &custom_argument_value_can_convert,
    &custom_argument_value_convert,
};

[[nodiscard]] inline caors::meta::type require_method_type() {
  const caors::error result =
      caors::registration::type_<method_actor>("caors.test.meta.method_actor")
          .property("value", &method_actor::value)
          .method("add", &method_actor::add)
          .method("add_to", &method_actor::add_to)
          .method("score", &method_actor::score)
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  auto reflected = caors::meta::find("caors.test.meta.method_actor");
  REQUIRE(reflected);
  return reflected;
}

[[nodiscard]] inline caors::meta::method require_method(const caors::meta::type& type,
                                                        std::string_view name) {
  auto method_set = type.find_method(name);
  REQUIRE(method_set);
  auto method = method_set.single();
  REQUIRE(method);
  return method;
}

} // namespace caors::tests::meta_method
