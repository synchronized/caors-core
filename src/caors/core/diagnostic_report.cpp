// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/diagnostic_report.h"
#include "caors/base/config.h"
#include "../base/utf8.h"

#include <cstring>
#include <string>

namespace caors {

void diagnostic_report::copy_text(std::string_view text) noexcept {
  const auto room = text_capacity - used_;
  if (text.size() > room) {
    truncated_ = incomplete_ = true;
    // 截点落在续字节时，回退到该码点的首字节之前。
    auto end = room;
    while (end && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80)
      --end;
    text = text.substr(0, end);
  }
  if (!detail::is_valid_utf8(text)) {
    incomplete_ = true;
    return;
  }
  if (!text.empty())
    std::memcpy(text_.data() + used_, text.data(), text.size());
  used_ += text.size();
}

std::optional<std::size_t> diagnostic_report::start(error source,
                                                    std::optional<std::size_t> parent) noexcept {
  if (parent && *parent >= size_) {
    incomplete_ = true;
    return {};
  }
  if (size_ == entry_capacity) {
    truncated_ = incomplete_ = true;
    return {};
  }
  const auto index = size_++;
  auto& entry = entries_[index];
  entry.value = source.value();
  entry.parent = parent;
  entry.begin = used_;
  copy_text(source.code().category().name());
  entry.split = entry.end = used_;
  return index;
}

std::optional<std::size_t>
diagnostic_report::append_message(error source, std::string_view message,
                                  std::optional<std::size_t> parent) noexcept {
  auto index = start(source, parent);
  if (index) {
    copy_text(message);
    entries_[*index].end = used_;
  }
  return index;
}

std::optional<std::size_t> diagnostic_report::append(error source,
                                                     std::optional<std::size_t> parent) noexcept {
  auto index = start(source, parent);
  if (!index)
    return {};
  if (used_ == text_capacity) {
    truncated_ = incomplete_ = true;
    return index;
  }
#if CAORS_HAS_EXCEPTIONS
  try {
    copy_text(source.code().message());
    entries_[*index].end = used_;
  } catch (...) {
    incomplete_ = true;
  }
#else
  // 无异常库无法接住第三方分类格式化的分配失败，调用方可显式提供消息。
  incomplete_ = true;
#endif
  return index;
}

std::optional<diagnostic_entry> diagnostic_report::at(std::size_t index) const noexcept {
  if (index >= size_)
    return {};
  const auto& item = entries_[index];
  const std::string_view bytes{text_.data(), used_};
  return diagnostic_entry{item.value, bytes.substr(item.begin, item.split - item.begin),
                          bytes.substr(item.split, item.end - item.split), item.parent};
}

} // namespace caors
