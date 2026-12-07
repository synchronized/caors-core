// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/string_name.h"
#include "caors/containers/string.h"
#include "caors/containers/unordered_set.h"
#include "caors/memory/memory_tag.h"

#include "../../detail/process_lifetime.h"
#include "caors/base/config.h"

#include <atomic>
#include <cstdlib>
#include <mutex>
#include <new>
#include <string_view>

namespace caors::identity {

struct string_name::entry {
  using allocator_type = memory::allocator<char>;
  entry(std::allocator_arg_t, allocator_type storage, std::string_view value)
      : text(value, storage), cached_hash(string_name::hash{}(value)) {}

  operator std::string_view() const noexcept { return text; }
  const containers::string text;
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

    if (entries_.size() >= limits_.max_entries || text.size() > limits_.max_text_bytes - bytes_)
      return nullptr;
    const auto* stored = &*entries_.emplace(text).first;
    bytes_ += text.size();
    return stored;
  }

  name_table_stats statistics() const {
    std::lock_guard lock(mutex_);
    return {limits_, entries_.size(), bytes_};
  }

  std::error_code set_limits(name_limits limits) {
    std::lock_guard lock(mutex_);
    if (limits.max_entries < entries_.size() || limits.max_text_bytes < bytes_)
      return std::make_error_code(std::errc::invalid_argument);
    limits_ = limits;
    return {};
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
  name_limits limits_;
  std::size_t bytes_ = 0;
  // 节点拥有文本，rehash 保留其地址。查找已有名称时直接使用借用的文本。
  using entry_allocator = memory::allocator<entry>;
  containers::unordered_set<entry, entry_hash, entry_equal> entries_{
      entry_allocator{memory::resource(memory::register_memory_tag("caors.string_name"))}};
};

string_name::string_name(const char* name)
    : string_name(name != nullptr ? std::string_view{name} : std::string_view{}) {}

string_name::string_name(std::string_view name) : string_name(intern(name)) {}

string_name::string_name(const std::string& name) : string_name(std::string_view{name}) {}

string_name string_name::intern(std::string_view name) {
  auto stored = try_intern(name);
  if (stored)
    return *stored;
#if CAORS_HAS_EXCEPTIONS
  if (stored.error() == std::errc::not_enough_memory)
    throw std::bad_alloc{};
  throw std::system_error(stored.error());
#else
  std::abort();
#endif
}

result<string_name, std::error_code> string_name::try_intern(std::string_view name) {
  if (name.empty())
    return string_name{};
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    if (auto* stored = table::instance().intern(name))
      return string_name{stored};
    return unexpected{std::make_error_code(std::errc::no_buffer_space)};
#if CAORS_HAS_EXCEPTIONS
  } catch (const std::bad_alloc&) {
    return unexpected{std::make_error_code(std::errc::not_enough_memory)};
  }
#endif
}

string_name string_name::try_intern(std::string_view name, error& status) {
  if (status)
    return {};
  auto stored = try_intern(name);
  if (!stored) {
    status = stored.error();
    return {};
  }
  return *stored;
}

name_table_stats string_name::statistics() { return table::instance().statistics(); }

std::error_code string_name::set_limits(name_limits limits) {
  return table::instance().set_limits(limits);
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

containers::string string_name::string(caors::memory::memory_resource& resource) const {
  return containers::string{view(), caors::memory::allocator<char>{resource}};
}

std::string string_name::to_string() const { return std::string{view()}; }

std::size_t string_name::hash::operator()(string_name name) const noexcept {
  return name.entry_ != nullptr ? name.entry_->cached_hash : (*this)(std::string_view{});
}

bool operator==(string_name lhs, std::string_view rhs) noexcept { return lhs.view() == rhs; }

bool operator==(std::string_view lhs, string_name rhs) noexcept { return lhs == rhs.view(); }

bool operator!=(string_name lhs, std::string_view rhs) noexcept { return !(lhs == rhs); }

bool operator!=(std::string_view lhs, string_name rhs) noexcept { return !(lhs == rhs); }

} // namespace caors::identity
