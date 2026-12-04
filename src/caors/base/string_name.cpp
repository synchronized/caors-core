// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/string.h"
#include "caors/base/unordered_set.h"
#include "caors/base/string_name.h"

#include "../detail/process_lifetime.h"


#include <atomic>
#include <mutex>
#include <string_view>

namespace caors::base {

struct string_name::entry {
  using allocator_type = base::allocator<char>;
  entry(std::allocator_arg_t, allocator_type storage, std::string_view value)
      : text(value, storage), cached_hash(string_name::hash{}(value)) {}

  operator std::string_view() const noexcept { return text; }
  const base::string text;
  const std::size_t cached_hash;
};

class string_name::table {
  struct entry_hash : string_name::hash {
    using string_name::hash::operator();
    std::size_t operator()(const entry& item) const noexcept { return item.cached_hash; }
  };

  struct entry_equal {
    using is_transparent = void;
    bool operator()(std::string_view left, std::string_view right) const noexcept {
      return left == right;
    }
  };

public:
  // 单纯查询不能触发标签和哈希桶的初始化。只在构造成功后发布完整的表。
  static table& instance() {
    static auto* const active = [] {
      auto* initialized = &::caors::detail::process_lifetime_instance<table>();
      published_.store(initialized, std::memory_order_release);
      return initialized;
    }();
    return *active;
  }

  static const table* published() noexcept { return published_.load(std::memory_order_acquire); }

  [[nodiscard]] const entry* intern(std::string_view text) {
    std::lock_guard lock(mutex_);
    const auto existing = entries_.find(text);
    if (existing != entries_.end()) {
      return &*existing;
    }

    return &*entries_.emplace(text).first;
  }

  [[nodiscard]] const entry* find_entry(std::string_view text) const {
    std::lock_guard lock(mutex_);
    const auto position = entries_.find(text);
    if (position == entries_.end()) {
      return nullptr;
    }

    return &*position;
  }

private:
  inline static constinit std::atomic<table*> published_{nullptr};
  mutable std::mutex mutex_;
  // 节点拥有文本，rehash 保留其地址。查找已有名称时直接使用借用的文本。
  using entry_allocator = base::allocator<entry>;
  base::unordered_set<entry, entry_hash, entry_equal> entries_{
      entry_allocator{base::resource(base::register_memory_tag("caors.string_name"))}};
};

string_name::string_name(const char* name)
    : string_name(name != nullptr ? std::string_view{name} : std::string_view{}) {}

string_name::string_name(std::string_view name) : string_name(intern(name)) {}

string_name::string_name(const std::string& name) : string_name(std::string_view{name}) {}

string_name string_name::intern(std::string_view name) {
  return name.empty() ? string_name{} : string_name{table::instance().intern(name)};
}

std::optional<string_name> string_name::find(std::string_view name) {
  if (name.empty()) {
    return string_name{};
  }
  const auto* active = table::published();
  const auto* found = active ? active->find_entry(name) : nullptr;
  if (found == nullptr) {
    return std::nullopt;
  }

  return string_name{found};
}

std::string_view string_name::view() const noexcept {
  return entry_ != nullptr ? std::string_view{entry_->text} : std::string_view{};
}

base::string string_name::string(memory_resource& resource) const {
  return base::string{view(), allocator<char>{resource}};
}

std::string string_name::to_string() const { return std::string{view()}; }

std::size_t string_name::hash::operator()(string_name name) const noexcept {
  return name.entry_ != nullptr ? name.entry_->cached_hash : (*this)(std::string_view{});
}

bool operator==(string_name lhs, std::string_view rhs) noexcept { return lhs.view() == rhs; }

bool operator==(std::string_view lhs, string_name rhs) noexcept { return lhs == rhs.view(); }

bool operator!=(string_name lhs, std::string_view rhs) noexcept { return !(lhs == rhs); }

bool operator!=(std::string_view lhs, string_name rhs) noexcept { return !(lhs == rhs); }

} // namespace caors::base
