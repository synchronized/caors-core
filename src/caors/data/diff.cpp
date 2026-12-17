// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/set.h"
#include "caors/containers/small_vector.h"
#include "caors/data/patch.h"
#include "map_key_order.h"

#include <algorithm>

namespace caors {
namespace {

// 所有指针都指向调用方的两棵不可变树。显式栈避免把值树深度映射到原生调用栈。
struct comparison {
  const value* before;
  const value* after;
  value_path path;
};

// 不可变复合节点复用同一载荷时，整棵子树相同，无需生成子路径。
const void* shared_node(const value& item) noexcept {
  switch (item.kind()) {
  case value_kind::sequence:
    return item.as_sequence();
  case value_kind::record:
    return item.as_record();
  case value_kind::set:
    return item.as_set();
  case value_kind::map:
    return item.as_map();
  case value_kind::tagged:
    return item.as_tagged();
  default:
    return nullptr;
  }
}

class diff_builder {
public:
  explicit diff_builder(std::optional<diff_limits> limits,
                        std::optional<std::size_t> max_operations = {})
      : limits_(limits), max_operations_(max_operations) {}

  result<value_patch, diff_errc> run(const value& before, const value& after) {
    if (!spend())
      return unexpected{diff_errc::work_limit};
    compare({&before, &after, {}});
    while (!pending_.empty() && !exhausted_) {
      auto node = std::move(pending_.back());
      pending_.pop_back();
      compare(std::move(node));
    }
    if (exhausted_)
      return unexpected{*exhausted_};
    return std::move(patch_);
  }

private:
  bool spend(std::size_t count = 1) {
    if (exhausted_)
      return false;
    if (!limits_)
      return true;
    if (count > limits_->max_work) {
      exhausted_ = diff_errc::work_limit;
      return false;
    }
    limits_->max_work -= count;
    return true;
  }

  void child(const value_path& parent, value_step step, const value& before, const value& after) {
    if (!spend() || !spend(parent.size()))
      return;
    if (const auto* node = shared_node(before); node && node == shared_node(after))
      return;
    auto path = parent;
    path.push_back(std::move(step));
    pending_.push_back({&before, &after, std::move(path)});
  }

  bool can_emit(const value_path& path) {
    if (!spend(path.size()))
      return false;
    if (max_operations_ && patch_.size() >= *max_operations_) {
      exhausted_ = diff_errc::output_limit;
      return false;
    }
    return true;
  }

  void emit(const value_path& path, patch_action action) {
    if (can_emit(path))
      patch_.push_back({path, std::move(action)});
  }

  // 字段和映射都已经规范排序。单次合并扫描区分新增、移除和待比较的共有项。
  template <typename Range, typename Less, typename Add, typename Remove, typename Shared>
  void merge(const Range& before, const Range& after, Less less, Add add, Remove remove,
             Shared shared) {
    auto a = before.begin();
    auto b = after.begin();
    while (a != before.end() || b != after.end()) {
      if (!spend())
        return;
      if (b == after.end() || (a != before.end() && less(*a, *b)))
        remove(*a++);
      else if (a == before.end() || less(*b, *a))
        add(*b++);
      else
        shared(*a++, *b++);
    }
  }

  void records(const value_path& path, const value_record& before, const value_record& after) {
    merge(
        before.fields, after.fields, [](const auto& a, const auto& b) { return a.name < b.name; },
        [&](const auto& b) { emit(path, record_insert{b}); },
        [&](const auto& a) { emit(path, record_remove{a.name}); },
        [&](const auto& a, const auto& b) {
          child(path, property_step{a.name}, a.content, b.content);
        });
  }

  void maps(const value_path& path, const value_map& before, const value_map& after) {
    merge(
        before.entries, after.entries,
        [](const auto& a, const auto& b) { return detail::map_key_less(a.key, b.key); },
        [&](const auto& b) { emit(path, map_insert{b}); },
        [&](const auto& a) { emit(path, map_remove{a.key}); },
        [&](const auto& a, const auto& b) { child(path, key_step{a.key}, a.content, b.content); });
  }

  void positional(const value_path& path, const value_sequence& before,
                  const value_sequence& after) {
    const auto common = std::min(before.elements.size(), after.elements.size());
    if (!spend(std::max(before.elements.size(), after.elements.size())))
      return;
    for (std::size_t i = 0; i < common && !exhausted_; ++i)
      child(path, index_step{i}, before.elements[i].content, after.elements[i].content);
    if (exhausted_)
      return;
    for (auto i = before.elements.size(); i > common && !exhausted_; --i)
      emit(path, sequence_remove{index_step{i - 1}});
    for (auto i = common; i < after.elements.size() && !exhausted_; ++i)
      emit(path, sequence_insert{i, after.elements[i]});
  }

  void identified(const value_path& path, const value_sequence& before,
                  const value_sequence& after) {
    // 先计入三个顺序扫描，再申请与输入宽度成比例的临时空间。
    if (!spend(after.elements.size()) || !spend(before.elements.size()) ||
        !spend(after.elements.size()))
      return;
    caors::set<caors::guid> wanted;
    for (const auto& item : after.elements)
      wanted.insert(item.identity);
    caors::vector<const sequence_element*> order;
    order.reserve(after.elements.size());
    for (const auto& item : before.elements) {
      if (exhausted_)
        return;
      if (wanted.contains(item.identity))
        order.push_back(&item);
      else
        emit(path, sequence_remove{identity_step{item.identity}});
    }
    for (std::size_t i = 0; i < after.elements.size() && !exhausted_; ++i) {
      const auto& item = after.elements[i];
      auto pos = order.begin() + i;
      auto found = pos;
      for (; found != order.end(); ++found) {
        if (!spend())
          return;
        if ((*found)->identity == item.identity)
          break;
      }
      if (found == order.end()) {
        if (!spend(static_cast<std::size_t>(order.end() - pos)))
          return;
        emit(path, sequence_insert{i, item});
        if (exhausted_)
          return;
        order.insert(pos, &item);
      } else {
        child(path, identity_step{item.identity}, (*found)->content, item.content);
        if (exhausted_)
          return;
        if (pos != found) {
          if (!spend(static_cast<std::size_t>(found - pos) + 1))
            return;
          emit(path, sequence_move{identity_step{item.identity}, i});
          if (exhausted_)
            return;
          std::rotate(pos, found, found + 1);
        }
      }
    }
  }

  void compare(comparison&& node) {
    const auto& a = *node.before;
    const auto& b = *node.after;
    if (&a == &b)
      return;
    if (a.kind() == b.kind()) {
      if (auto* r = a.as_record()) {
        auto* other = b.as_record();
        if (r == other)
          return;
        if (r->type == other->type)
          return records(node.path, *r, *other);
      } else if (auto* set = a.as_set()) {
        if (set != b.as_set())
          merge(
              set->elements, b.as_set()->elements, detail::map_key_less,
              [&](const value& v) { emit(node.path, set_insert{v}); },
              [&](const value& v) { emit(node.path, set_remove{v}); },
              [](const value&, const value&) {});
        return;
      } else if (auto* m = a.as_map()) {
        if (m != b.as_map())
          maps(node.path, *m, *b.as_map());
        return;
      } else if (auto* s = a.as_sequence()) {
        auto* other = b.as_sequence();
        if (s == other)
          return;
        if (s->mode == other->mode) {
          if (s->mode == sequence_mode::identified)
            return identified(node.path, *s, *other);
          return positional(node.path, *s, *other);
        }
      } else if (auto* t = a.as_tagged()) {
        auto* other = b.as_tagged();
        if (t == other)
          return;
        if (t->tag == other->tag)
          return child(node.path, tagged_step{t->tag}, t->content, other->content);
      } else if (a == b) {
        return;
      }
    }
    if (can_emit(node.path))
      patch_.push_back({std::move(node.path), replace_value{b}});
  }

  std::optional<diff_limits> limits_;
  std::optional<std::size_t> max_operations_;
  std::optional<diff_errc> exhausted_;
  // 小记录及单叶变更通常只有很少的待比较子项；宽节点仍可增长。
  caors::small_vector<comparison, 4> pending_;
  value_patch patch_;
};
} // namespace

value_patch diff(const value& before, const value& after) {
  return *diff_builder{std::nullopt}.run(before, after);
}

result<value_patch, diff_errc> diff(const value& before, const value& after, diff_limits limits) {
  return diff_builder{limits}.run(before, after);
}

result<value_patch, diff_errc> diff(const value& before, const value& after, diff_limits limits,
                                    std::size_t max_operations) {
  return diff_builder{limits, max_operations}.run(before, after);
}
} // namespace caors
