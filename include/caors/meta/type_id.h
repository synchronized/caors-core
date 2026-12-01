// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_TYPE_ID_H_
#define CAORS_META_TYPE_ID_H_

#include "caors/base/native_identity.h"
#include "caors/core/type_guid.h"
#include "caors/export.h"
#include "caors/meta/detail/canonical_type_name.h"
#include "caors/meta/identity_id.h"

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <typeinfo>

namespace caors::meta {

using type_guid = core::type_guid;

namespace detail {

/**
 * @brief 按 canonical C++ 类型名称获取进程内唯一类型 ID。
 *
 * 名称文本只在调用期间借用，runtime 会为首次出现的名称保存副本。名称不能为空。首次创建
 * 所需的内存分配失败或 ID 空间耗尽属于不可恢复的 runtime 初始化失败。使用指针和长度参数
 * 是为了避免在动态库 ABI 上传递标准库字符串类型。
 */
[[nodiscard]] CAORS_API type_id get_or_create_type_id(const char* canonical_name,
                                                      std::size_t length) noexcept;

template <typename T> [[nodiscard]] inline type_id type_id_of_cpp_type() noexcept {
  using type = std::remove_cvref_t<T>;
  if constexpr (base::shared_native_type<type>) {
    // 旧接口承诺 noexcept；与其原有初始化失败行为保持一致。
    const auto result = base::type_id_of<type>();
    if (!result.id)
      std::terminate();
    return result.id;
  } else {
    constexpr std::string_view canonical_name = canonical_cpp_type_name<type>();
    static const type_id id = get_or_create_type_id(canonical_name.data(), canonical_name.size());
    return id;
  }
}

/** @brief 按已注册 C++ RTTI 查询当前进程内类型 id。 */
[[nodiscard]] CAORS_API type_id type_id_of_cpp_type_info(const std::type_info& info) noexcept;

} // namespace detail

} // namespace caors::meta

#endif
