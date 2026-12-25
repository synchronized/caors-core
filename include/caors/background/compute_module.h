// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/background/module.h"
#include "caors/platform/detection.h"

#include <cstdlib>
#include <type_traits>

namespace caors::background {
/** @brief 模块内具名操作。名称借用静态字符串，容量以字节计。 */
template <output_mode Mode> struct basic_operation_spec {
  std::string_view name;
  std::size_t max_input, max_output;
  using function = std::conditional_t<Mode == output_mode::owned, owned_compute_fn, compute_fn>;

  /** @brief 将模块内编号与对应模式的入口组合。Web 宿主省略入口。 */
  constexpr operation entry(operation_id key, function fn = nullptr) const noexcept {
    if constexpr (Mode == output_mode::owned)
      return operation::owned(key, max_input, max_output, fn);
    else
      return {key, max_input, max_output, fn};
  }
};
/** @brief 由服务预分配输出。 */
using operation_spec = basic_operation_spec<output_mode::preallocated>;
/** @brief 由计算入口移交输出。 */
using owned_operation_spec = basic_operation_spec<output_mode::owned>;

namespace detail {
template <std::size_t N> struct module_name {
  char data[N];
  consteval module_name(const char (&name)[N]) {
    static_assert(N > 1, "模块名不能为空");
    for (std::size_t i = 0; i < N - 1; ++i) {
      char c = name[i];
      if (!(c >= 'a' && c <= 'z') && !(i && ((c >= '0' && c <= '9') || c == '_')))
        std::abort();
      data[i] = c;
    }
    data[N - 1] = '\0';
  }
};

#if CAORS_PLATFORM_WEB && !defined(CAORS_COMPUTE_WORKER)
template <module_name Name> struct worker_key {};
template <module_name Name> const char* worker_filename() noexcept {
  // 按模块名选择 CMake 生成的独立翻译单元，宿主不引用计算入口。
  extern const char* worker_path(worker_key<Name>) noexcept;
  return worker_path(worker_key<Name>{});
}
#endif
}

/** @brief 从静态计算模块取得底层服务描述。借用的操作表和清单全程有效。 */
template <class Module> constexpr module describe_module() noexcept;

/** @brief 按声明顺序分配编号，自动生成握手清单。操作须为静态常量，模块名与构建目标一致。 */
template <detail::module_name Name, const auto&... Specs> class compute_module {
  static_assert(sizeof...(Specs) > 0);
  using table = std::array<operation, sizeof...(Specs)>;
  template <class Module> friend constexpr module describe_module() noexcept;
  template <const auto& S> using identity = std::integral_constant<decltype(S), S>;
  template <const auto& S> static consteval auto index() {
    constexpr bool matches[]{std::is_same_v<identity<S>, identity<Specs>>...};
    for (std::size_t i = 0; i < sizeof...(Specs); ++i)
      if (matches[i])
        return i;
    return sizeof...(Specs);
  }
  static consteval bool valid() {
    constexpr std::array names{Specs.name...};
    for (std::size_t i = 0; i < names.size(); ++i) {
      if (names[i].empty() || names[i].find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") !=
                                  std::string_view::npos)
        return false;
      for (std::size_t j = 0; j < i; ++j)
        if (names[i] == names[j])
          return false;
    }
    return true;
  }
  static_assert(valid(), "操作名必须非空、唯一且仅含小写字母、数字和下划线");
  static_assert(((Specs.max_input > 0 && Specs.max_input <= INT32_MAX && Specs.max_output > 0 &&
                  Specs.max_output <= INT32_MAX) &&
                 ...),
                "操作容量必须在 1 到 INT32_MAX 之间");

  template <const auto& S> class binding {
    friend class compute_module;
    using function = typename std::remove_cvref_t<decltype(S)>::function;
    function fn;
    consteval explicit binding(function entry) : fn(entry) {}
  };

public:
  /** @brief 按声明对象身份检查归属，名称相同的其他对象不能代替。 */
  template <const auto& S> static constexpr bool contains = index<S>() < sizeof...(Specs);

  /** @brief 查询底层服务所用的局部编号。 */
  template <const auto& S>
    requires contains<S>
  static consteval operation_id key() {
    return {static_cast<std::uint32_t>(index<S>() + 1)};
  }

  /** @brief 只能由本模块的 implement 构造，禁止混用其他模块的表。 */
  class bindings {
    friend class compute_module;
    table values_;
    consteval explicit bindings(table values) : values_(values) {}
  };

  /** @brief 按操作的输出模式校验函数签名。 */
  template <const auto& S>
    requires contains<S>
  static consteval auto bind(typename std::remove_cvref_t<decltype(S)>::function fn) {
    if (!fn)
      std::abort();
    return binding<S>{fn};
  }

  /** @brief 每项须且仅须绑定一次，实参顺序不影响分派。 */
  template <const auto&... Bound> static consteval bindings implement(binding<Bound>... entries) {
    static_assert(sizeof...(Bound) == sizeof...(Specs), "缺少操作绑定或绑定数量过多");
    table result{};
    ((result[index<Bound>()] = Bound.entry(key<Bound>(), entries.fn)), ...);
    for (const auto& item : result)
      if (!item.key.id)
        std::abort();
    return bindings{result};
  }

private:
  static constexpr const table& implementations_of(const bindings& bound) noexcept {
    return bound.values_;
  }
  inline static constexpr table declarations{Specs.entry(key<Specs>())...};
  // 以零结尾，区分同容量操作的顺序和输出模式。
  template <std::size_t N> static consteval auto manifest(const char (&name)[N]) {
    // 每项除名称外另存分隔符、模式和两个八位十六进制容量。
    std::array<char, N + (Specs.name.size() + ...) + sizeof...(Specs) * 18> text{};
    std::size_t at = 0;
    for (std::size_t i = 0; i < N - 1; ++i)
      text[at++] = name[i];
    std::array names{Specs.name...};
    for (auto& item : declarations) {
      text[at++] = '|';
      for (char c : names[item.key.id - 1])
        text[at++] = c;
      text[at++] = item.mode == output_mode::owned ? 'o' : 'p';
      for (auto n : {item.max_input, item.max_output})
        for (int shift = 28; shift >= 0; shift -= 4)
          text[at++] = "0123456789abcdef"[(n >> shift) & 15];
    }
    return text;
  }
  inline static constexpr auto manifest_ = manifest(Name.data);
  static constexpr auto name_ = Name;
};

template <class Module> constexpr module describe_module() noexcept {
#if CAORS_PLATFORM_WEB && !defined(CAORS_COMPUTE_WORKER)
  return {Module::declarations, Module::manifest_.data(), detail::worker_filename<Module::name_>()};
#else
  return {Module::implementations_of(Module::implementations), Module::manifest_.data(), {}};
#endif
}
} // namespace caors::background
