// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SRC_TASKS_TASK_QUEUE_H_
#define CAORS_SRC_TASKS_TASK_QUEUE_H_

#include "caors/base/assert.h"
#include "caors/tasks/task.h"

#include <memory>
#include <utility>

namespace caors::tasks::detail {

// 调用方负责同步；空队列及摘取整批任务均不分配，关闭路径不依赖额外可用内存。
class task_queue final {
  struct node final {
    explicit node(task&& value) : next_task(std::move(value)) {}
    task next_task;
    node* next = nullptr;
  };

public:
  explicit task_queue(memory_resource* resource) noexcept : resource_(resource) {}
  task_queue(const task_queue&) = delete;
  task_queue& operator=(const task_queue&) = delete;
  ~task_queue() noexcept { clear(); }

  bool empty() const noexcept { return head_ == nullptr; }
  std::size_t size() const noexcept { return count_; }

  struct node_deleter {
    memory_resource* resource{};
    void operator()(node* value) const noexcept { memory::destroy(value, resource); }
  };
  using entry_owner = std::unique_ptr<node, node_deleter>;

  // 在锁外构造和销毁回调，锁内仅摘挂节点。
  [[nodiscard]] entry_owner prepare(task&& next) const {
    return entry_owner{memory::make<node>(resource_, std::move(next)), node_deleter{resource_}};
  }

  void push_back(entry_owner prepared) noexcept {
    auto* entry = prepared.release();
    if (tail_ != nullptr) {
      tail_->next = entry;
    } else {
      head_ = entry;
    }
    tail_ = entry;
    ++count_;
  }

  entry_owner take_front() noexcept {
    node* entry = head_;
    head_ = entry->next;
    if (head_ == nullptr) {
      tail_ = nullptr;
    }
    --count_;
    return entry_owner{entry, node_deleter{resource_}};
  }

  void swap(task_queue& other) noexcept {
    CAORS_ASSERT(resource_ == other.resource_);
    std::swap(head_, other.head_);
    std::swap(tail_, other.tail_);
    std::swap(count_, other.count_);
  }

  void clear() noexcept {
    while (!empty()) {
      (void)take_front();
    }
  }

private:
  memory_resource* const resource_;
  node* head_ = nullptr;
  node* tail_ = nullptr;
  std::size_t count_ = 0;
};

} // namespace caors::tasks::detail

#endif
