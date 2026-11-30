// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_TESTS_FAILING_RESOURCE_H_
#define CAORS_TESTS_FAILING_RESOURCE_H_

#include <cstddef>
#include <limits>
#include <memory_resource>
#include <new>

namespace caors::tests {

// 单线程分配故障注入；计数包含失败的那次申请。
class failing_resource final : public std::pmr::memory_resource {
public:
  std::size_t allocations{};
  std::size_t bytes_in_use{};
  std::size_t fail_at = std::numeric_limits<std::size_t>::max();

private:
  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    if (++allocations == fail_at)
      throw std::bad_alloc{};
    void* ptr = std::pmr::new_delete_resource()->allocate(bytes, alignment);
    bytes_in_use += bytes;
    return ptr;
  }
  void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override {
    std::pmr::new_delete_resource()->deallocate(ptr, bytes, alignment);
    bytes_in_use -= bytes;
  }
  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }
};

} // namespace caors::tests

#endif
