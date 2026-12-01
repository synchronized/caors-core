// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/string_name.h"

#include "../detail/process_lifetime.h"

#include "caors/base/allocator.h"
#include "caors/memory/resource.h"

#include <mutex>
#include <string_view>
#include <unordered_set>

namespace caors::core {

namespace detail {

struct string_name_entry {
  using allocator_type = base::allocator<char>;
  string_name_entry(std::allocator_arg_t, allocator_type storage, std::string_view value)
      : text(value, storage), hash(string_name_hash{}(value)) {}

  operator std::string_view() const noexcept { return text; }
  const std::basic_string<char, std::char_traits<char>, allocator_type> text;
  const std::size_t hash;
};

} // namespace detail

namespace {

struct entry_hash : string_name_hash {
  using string_name_hash::operator();
  std::size_t operator()(const detail::string_name_entry& entry) const noexcept {
    return entry.hash;
  }
};

struct entry_equal {
  using is_transparent = void;
  bool operator()(std::string_view left, std::string_view right) const noexcept {
    return left == right;
  }
};

class string_name_table {
public:
  [[nodiscard]] const detail::string_name_entry* intern(std::string_view text) {
    if (text.empty()) {
      return nullptr;
    }

    std::lock_guard lock(mutex_);
    const auto existing = entries_.find(text);
    if (existing != entries_.end()) {
      return &*existing;
    }

    return &*entries_.emplace(text).first;
  }

  [[nodiscard]] const detail::string_name_entry* find_entry(std::string_view text) const {
    std::lock_guard lock(mutex_);
    const auto position = entries_.find(text);
    if (position == entries_.end()) {
      return nullptr;
    }

    return &*position;
  }

private:
  mutable std::mutex mutex_;
  // 节点拥有文本，rehash 保留其地址。查找已有名称时直接使用借用的文本。
  using entry_allocator = base::allocator<detail::string_name_entry>;
  std::unordered_set<detail::string_name_entry, entry_hash, entry_equal, entry_allocator> entries_{
      entry_allocator{base::resource(base::register_memory_tag("caors.string_name"))}};
};

[[nodiscard]] string_name_table& get_string_name_table() {
  return ::caors::detail::process_lifetime_instance<string_name_table>();
}

} // namespace

string_name::string_name(const char* name)
    : string_name(name != nullptr ? std::string_view{name} : std::string_view{}) {}

string_name::string_name(std::string_view name) : entry_(get_string_name_table().intern(name)) {}

string_name::string_name(const std::string& name) : string_name(std::string_view{name}) {}

std::optional<string_name> string_name::find(std::string_view name) {
  const detail::string_name_entry* entry = get_string_name_table().find_entry(name);
  if (entry == nullptr) {
    return std::nullopt;
  }

  return string_name{entry};
}

std::string_view string_name::view() const noexcept {
  return entry_ != nullptr ? std::string_view{entry_->text} : std::string_view{};
}

caors::core::string string_name::string(memory::memory_resource* resource) const {
  return caors::core::string{view(), allocator<char>{resource}};
}

std::string string_name::to_string() const { return std::string{view()}; }

std::size_t string_name_hash::operator()(string_name name) const noexcept {
  return name.entry_ != nullptr ? name.entry_->hash : (*this)(std::string_view{});
}

bool operator==(string_name lhs, std::string_view rhs) { return lhs.view() == rhs; }

bool operator==(std::string_view lhs, string_name rhs) { return lhs == rhs.view(); }

bool operator!=(string_name lhs, std::string_view rhs) { return !(lhs == rhs); }

bool operator!=(std::string_view lhs, string_name rhs) { return !(lhs == rhs); }

} // namespace caors::core
