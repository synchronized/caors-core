// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/small_vector.h"
#include "caors/containers/string.h"
#include "caors/serialization/error.h"
#include "caors/serialization/writer.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace caors::serialization::detail {

/** @brief 直接格式后端共用记录和位置序列的边界检查，复用已有的文本与字节编码器。 */
template <class Backend> class direct_writer : public writer {
public:
  error write_null() override {
    return atom([&] { return backend_.write_null(); });
  }
  error write_bool(bool n) override {
    return atom([&] { return backend_.write_bool(n); });
  }
  error write_i64(std::int64_t n) override {
    return atom([&] { return backend_.write_i64(n); });
  }
  error write_u64(std::uint64_t n) override {
    return atom([&] { return backend_.write_u64(n); });
  }
  error write_f32(float n) override {
    return std::isfinite(n) ? atom([&] { return backend_.write_f32(n); })
                            : fail(errc::invalid_argument);
  }
  error write_f64(double n) override {
    return std::isfinite(n) ? atom([&] { return backend_.write_f64(n); })
                            : fail(errc::invalid_argument);
  }
  error write_string(std::string_view s) override {
    return atom([&] { return backend_.write_string(s); });
  }
  error write_guid(caors::guid id) override {
    char text[caors::guid::text_size];
    return write_string(id.format_to(text));
  }
  error begin_record(caors::guid, std::size_t count) override { return begin(true, count); }
  error field(std::string_view name) override {
    if (failure_.failed())
      return failure_;
    if (frames_.empty() || !frames_.back().record || frames_.back().pending ||
        !frames_.back().remaining)
      return fail(errc::invalid_argument);
    const auto start = names_.begin() + static_cast<std::ptrdiff_t>(frames_.back().name_offset);
    auto& parent = frames_.back();
    // 冻结计划按字段名排序，手写乱序事件仍需检查整个记录。
    const auto view = [&](name_slice slice) {
      return std::string_view{name_bytes_}.substr(slice.offset, slice.size);
    };
    if (start != names_.end() && name <= view(names_.back()))
      parent.sorted = false;
    if (!parent.sorted && std::ranges::find(start, names_.end(), name, view) != names_.end())
      return fail(errc::duplicate_name);
    if (auto status = backend_.named_field(name); status.failed())
      return fail(status);
    names_.push_back({name_bytes_.size(), name.size()});
    name_bytes_.append(name);
    frames_.back().pending = true;
    return {};
  }
  error end_record() override { return end(true); }
  error begin_sequence(caors::sequence_mode mode, std::size_t count) override {
    if (mode != caors::sequence_mode::positional)
      return fail(errc::unsupported);
    return begin(false, count);
  }
  error end_sequence() override { return end(false); }

  // 这些种类的普通格式表示依赖冻结契约，由格式入口选择相应编码器。
  error element_identity(caors::guid) override { return fail(errc::unsupported); }
  error write_binary(std::span<const std::byte>) override { return fail(errc::unsupported); }
  error begin_set(std::size_t) override { return fail(errc::unsupported); }
  error end_set() override { return fail(errc::unsupported); }
  error begin_map(std::size_t) override { return fail(errc::unsupported); }
  error key(const caors::value&) override { return fail(errc::unsupported); }
  error end_map() override { return fail(errc::unsupported); }
  error begin_tagged(caors::value_tag) override { return fail(errc::unsupported); }
  error end_tagged() override { return fail(errc::unsupported); }

  void reset() {
    frames_.clear();
    names_.clear();
    name_bytes_.clear();
    failure_ = {};
    finished_ = false;
    backend_.reset();
  }

protected:
  template <class... Args>
  explicit direct_writer(caors::memory_resource* scratch, Args&&... args)
      : backend_(std::forward<Args>(args)...), frames_(caors::allocator<frame>{scratch}),
        names_(caors::allocator<name_slice>{scratch}),
        name_bytes_(caors::allocator<char>{scratch}) {}
  Backend backend_;

private:
  struct name_slice {
    std::size_t offset;
    std::size_t size;
  };
  struct frame {
    bool record;
    bool pending;
    bool sorted;
    std::size_t remaining;
    std::size_t index;
    std::size_t name_offset;
  };
  error fail(error cause) {
    if (failure_.ok())
      failure_ = cause;
    return failure_;
  }
  error start_value() {
    if (failure_.failed())
      return failure_;
    if (frames_.empty())
      return finished_ ? fail(errc::invalid_argument) : error{};
    auto& parent = frames_.back();
    if (!parent.remaining || (parent.record && !parent.pending))
      return fail(errc::invalid_argument);
    return parent.record ? error{} : backend_.begin_element(parent.index);
  }
  error finish_value() {
    if (frames_.empty()) {
      finished_ = true;
      return {};
    }
    auto& parent = frames_.back();
    auto status = parent.record ? backend_.end_field() : backend_.end_element();
    if (status.ok()) {
      --parent.remaining;
      ++parent.index;
      parent.pending = false;
    }
    return fail(status);
  }
  template <class Emit> error atom(Emit emit) {
    if (auto status = start_value(); status.failed())
      return fail(status);
    if (auto status = emit(); status.failed())
      return fail(status);
    return finish_value();
  }
  error begin(bool record, std::size_t count) {
    if (auto status = start_value(); status.failed())
      return fail(status);
    if (auto status = record ? backend_.begin_object() : backend_.begin_array(count); status.failed())
      return fail(status);
    frames_.push_back({record, false, true, count, 0, names_.size()});
    return {};
  }
  error end(bool record) {
    if (failure_.failed())
      return failure_;
    if (frames_.empty() || frames_.back().record != record || frames_.back().remaining)
      return fail(errc::invalid_argument);
    if (auto status = record ? backend_.end_object() : backend_.end_array(); status.failed())
      return fail(status);
    const auto offset = frames_.back().name_offset;
    if (offset < names_.size()) {
      name_bytes_.resize(names_[offset].offset);
      names_.resize(offset);
    }
    frames_.pop_back();
    return finish_value();
  }
  caors::small_vector<frame, 8> frames_;
  caors::small_vector<name_slice, 8> names_;
  caors::string name_bytes_;
  error failure_{};
  bool finished_ = false;
};
} // namespace caors::serialization::detail
