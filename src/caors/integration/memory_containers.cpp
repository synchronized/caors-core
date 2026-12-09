// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/memory_containers.h"

#include <cstring>
#include <limits>

namespace caors::integration {
namespace {

struct snapshot_pass {
  std::span<memory::memory_debug_record> records;
  std::span<char> text;
  std::size_t count = 0;
  std::size_t bytes = 0;
  bool overflow = false;

  const char* copy_text(const char* value) noexcept {
    if (!value)
      return nullptr;
    const auto size = std::strlen(value) + 1;
    if (size > (std::numeric_limits<std::size_t>::max)() - bytes) {
      overflow = true;
      return nullptr;
    }
    const auto offset = bytes;
    bytes += size;
    if (bytes > text.size())
      return nullptr;
    return static_cast<char*>(std::memcpy(text.data() + offset, value, size));
  }

  static void visit(const memory::memory_debug_record& record, void* context) noexcept {
    auto& pass = *static_cast<snapshot_pass*>(context);
    auto copy = record;
    copy.label = pass.copy_text(record.label);
    copy.file_name = pass.copy_text(record.file_name);
    copy.function_name = pass.copy_text(record.function_name);
    if (pass.count < pass.records.size())
      pass.records[pass.count] = copy;
    ++pass.count;
  }
};

} // namespace

bool live_allocation_snapshot::refresh(const memory::debug_tracking_resource& source) {
  // 显式零长度，使调试 STL 创建容器代理时的分配失败也能向调用方传播。
  decltype(records_) records(0, records_.get_allocator());
  decltype(text_) text(0, text_.get_allocator());
  // 首次遍历量取容量，再允许三次填充。只提交同一次遍历中的记录与文本。
  constexpr unsigned fill_attempts = 3;
  for (unsigned attempt = 0; attempt <= fill_attempts; ++attempt) {
    snapshot_pass pass{records, text};
    source.for_each_live_allocation(snapshot_pass::visit, &pass);
    if (pass.overflow || pass.count > records.max_size() || pass.bytes > text.max_size())
      return false;
    if (pass.count <= records.size() && pass.bytes <= text.size()) {
      records.resize(pass.count);
      records_.swap(records);
      text_.swap(text);
      return true;
    }
    if (attempt != fill_attempts) {
      records.resize(pass.count);
      text.resize(pass.bytes);
    }
  }
  return false;
}

} // namespace caors::integration
