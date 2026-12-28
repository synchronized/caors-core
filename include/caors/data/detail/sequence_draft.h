// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/data/value.h"
#include <algorithm>
#include <utility>
#include <variant>

namespace caors::detail {
// 普通序列只暂存值。解码期间子值可以尚未填充，发布时由值工厂统一验证身份。
class sequence_draft {
public:
  explicit sequence_draft(sequence_mode mode, memory_resource* scratch = nullptr)
      : mode_(mode), storage_(std::in_place_index<0>, scratch) {
    if (mode == sequence_mode::identified)
      storage_.emplace<1>(scratch);
  }

  explicit sequence_draft(const value_sequence& source, std::size_t extra = 0)
      : sequence_draft(source.mode()) {
    reserve(source.size() + extra);
    for (std::size_t i = 0; i < source.size(); ++i)
      append(*source.identity_at(i)) = source[i];
  }

  sequence_mode mode() const noexcept { return mode_; }
  std::size_t size() const noexcept {
    return std::visit([](const auto& items) { return items.size(); }, storage_);
  }
  void reserve(std::size_t n) {
    std::visit([n](auto& items) { items.reserve(n); }, storage_);
  }
  void clear() {
    std::visit([](auto& items) { items.clear(); }, storage_);
  }
  bool contains(guid id) const {
    const auto* items = std::get_if<1>(&storage_);
    return items && std::ranges::find(*items, id, &sequence_element::identity) != items->end();
  }
  value& append(guid id) {
    if (auto* values = std::get_if<0>(&storage_))
      return values->emplace_back();
    return std::get<1>(storage_).emplace_back(sequence_element{id, {}}).content;
  }
  void insert(std::size_t i, sequence_element element) {
    if (auto* values = std::get_if<0>(&storage_))
      values->insert(values->begin() + i, std::move(element.content));
    else {
      auto& items = std::get<1>(storage_);
      items.insert(items.begin() + i, std::move(element));
    }
  }
  value& operator[](std::size_t i) {
    if (auto* values = std::get_if<0>(&storage_))
      return (*values)[i];
    return std::get<1>(storage_)[i].content;
  }
  void erase(std::size_t i) {
    std::visit([i](auto& items) { items.erase(items.begin() + i); }, storage_);
  }
  result<value> publish() const {
    if (mode_ == sequence_mode::positional)
      return value::sequence(std::get<0>(storage_));
    if (mode_ == sequence_mode::identified)
      return value::sequence(mode_, std::get<1>(storage_));
    return unexpected{error{errc::invalid_argument}};
  }

private:
  sequence_mode mode_;
  std::variant<caors::vector<value>, caors::vector<sequence_element>> storage_;
};
} // namespace caors::detail
