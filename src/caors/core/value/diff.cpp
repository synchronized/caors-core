// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/set.h"
#include "caors/core/value/patch.h"
#include "map_key_order.h"

#include <algorithm>

namespace caors::core {
namespace {

// 所有指针都指向调用方的两棵不可变树。显式栈避免把值树深度映射到原生调用栈。
struct comparison {
  const value* before;
  const value* after;
  value_path path;
};

class diff_builder {
public:
  value_patch run(const value& before, const value& after) {
    pending_.push_back({&before, &after, {}});
    while (!pending_.empty()) {
      auto node = std::move(pending_.back());
      pending_.pop_back();
      compare(node);
    }
    return std::move(patch_);
  }

private:
  void child(const value_path& parent, value_step step, const value& before, const value& after) {
    auto path = parent;
    path.push_back(std::move(step));
    pending_.push_back({&before, &after, std::move(path)});
  }

  // 字段和映射都已经规范排序。单次合并扫描区分新增、移除和待比较的共有项。
  template <typename Range, typename Less, typename Add, typename Remove, typename Shared>
  void merge(const Range& before, const Range& after, Less less, Add add, Remove remove,
             Shared shared) {
    auto a = before.begin();
    auto b = after.begin();
    while (a != before.end() || b != after.end()) {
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
        [&](const auto& b) { patch_.push_back({path, record_insert{b}}); },
        [&](const auto& a) { patch_.push_back({path, record_remove{a.name}}); },
        [&](const auto& a, const auto& b) {
          child(path, property_step{a.name}, a.content, b.content);
        });
  }

  void maps(const value_path& path, const value_map& before, const value_map& after) {
    merge(
        before.entries, after.entries,
        [](const auto& a, const auto& b) { return detail::map_key_less(a.key, b.key); },
        [&](const auto& b) { patch_.push_back({path, map_insert{b}}); },
        [&](const auto& a) { patch_.push_back({path, map_remove{a.key}}); },
        [&](const auto& a, const auto& b) { child(path, key_step{a.key}, a.content, b.content); });
  }

  void positional(const value_path& path, const value_sequence& before,
                  const value_sequence& after) {
    const auto common = std::min(before.elements.size(), after.elements.size());
    for (std::size_t i = 0; i < common; ++i)
      child(path, index_step{i}, before.elements[i].content, after.elements[i].content);
    for (auto i = before.elements.size(); i > common; --i)
      patch_.push_back({path, sequence_remove{index_step{i - 1}}});
    for (auto i = common; i < after.elements.size(); ++i)
      patch_.push_back({path, sequence_insert{i, after.elements[i]}});
  }

  void identified(const value_path& path, const value_sequence& before,
                  const value_sequence& after) {
    base::set<base::guid> wanted;
    for (const auto& item : after.elements)
      wanted.insert(item.identity);
    base::vector<const sequence_element*> order;
    order.reserve(after.elements.size());
    for (const auto& item : before.elements) {
      if (wanted.contains(item.identity))
        order.push_back(&item);
      else
        patch_.push_back({path, sequence_remove{identity_step{item.identity}}});
    }
    for (std::size_t i = 0; i < after.elements.size(); ++i) {
      const auto& item = after.elements[i];
      auto pos = order.begin() + i;
      auto found = std::find_if(pos, order.end(),
                                [&](const auto* old) { return old->identity == item.identity; });
      if (found == order.end()) {
        patch_.push_back({path, sequence_insert{i, item}});
        order.insert(pos, &item);
      } else {
        child(path, identity_step{item.identity}, (*found)->content, item.content);
        if (pos != found) {
          patch_.push_back({path, sequence_move{identity_step{item.identity}, i}});
          std::rotate(pos, found, found + 1);
        }
      }
    }
  }

  void compare(const comparison& node) {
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
    patch_.push_back({node.path, replace_value{b}});
  }

  base::vector<comparison> pending_;
  value_patch patch_;
};
} // namespace

value_patch diff(const value& before, const value& after) {
  return diff_builder{}.run(before, after);
}
} // namespace caors::core
