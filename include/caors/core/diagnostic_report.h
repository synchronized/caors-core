// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/error.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace caors {

/** @brief 单条诊断的只读视图。文本借用报告本身，分类名称仅供显示。 */
struct diagnostic_entry {
  int value;                         ///< 原错误分类中的数值。
  std::string_view category;         ///< 采集时复制的分类显示名。
  std::string_view message;          ///< 采集时复制的消息。
  std::optional<std::size_t> parent; ///< 被解释的上层条目，没有时为根。
};

/** @brief 固定容量的诊断快照。独立拥有文本，不延长分类或模块寿命。写入时须独占。 */
class diagnostic_report final {
public:
  static constexpr std::size_t entry_capacity = 8;   ///< 根和原因合计条目数上限。
  static constexpr std::size_t text_capacity = 1024; ///< 分类名称和消息共用的 UTF-8 字节数上限。

  /** @brief 分类须仍然有效。采集分类消息可能临时分配，失败时仍保留数值及可用名称。
   * 返回新条目下标。容量已满或父下标不指向已有条目时返回空。
   */
  [[nodiscard]] CAORS_API std::optional<std::size_t>
  append(error source, std::optional<std::size_t> parent = {}) noexcept;
  /** @brief 使用显式消息，跳过分类消息格式化。分类须在调用期间有效。 */
  [[nodiscard]] CAORS_API std::optional<std::size_t>
  append_message(error source, std::string_view message,
                 std::optional<std::size_t> parent = {}) noexcept;
  /** @brief 返回只读条目，越界返回空。赋值或销毁报告后视图失效。 */
  [[nodiscard]] CAORS_API std::optional<diagnostic_entry> at(std::size_t index) const noexcept;
  /** @brief 已保存的条目数。 */
  [[nodiscard]] std::size_t size() const noexcept { return size_; }
  /** @brief 条目或文本超出预算。 */
  [[nodiscard]] bool truncated() const noexcept { return truncated_; }
  /** @brief 信息因容量、格式化失败、非法编码或无效父下标而缺失。 */
  [[nodiscard]] bool incomplete() const noexcept { return incomplete_; }

private:
  struct record {
    int value{};
    std::optional<std::size_t> parent;
    std::size_t begin{}, split{}, end{};
  };
  std::optional<std::size_t> start(error source, std::optional<std::size_t> parent) noexcept;
  void copy_text(std::string_view text) noexcept;
  std::array<record, entry_capacity> entries_{};
  std::array<char, text_capacity> text_{};
  std::size_t size_{}, used_{};
  bool truncated_{}, incomplete_{};
};

} // namespace caors
