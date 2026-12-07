// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/memory_resource.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace caors::memory {

/** @brief arena_resource 的运行状态快照。 */
struct arena_resource_statistics {
  std::size_t bytes_in_use = 0;
  std::size_t peak_bytes_in_use = 0;
  /** @brief 当前保留的自有块数量，借用的初始缓冲区单独管理。 */
  std::size_t chunk_count = 0;
  std::size_t peak_chunk_count = 0;
  std::size_t large_allocation_count = 0;
  std::size_t mark_count = 0;
  std::size_t rewind_count = 0;
  std::size_t release_count = 0;
  std::size_t reset_count = 0;
};

/**
 * @brief 支持作用域标记与批量回滚的单调内存资源。
 *
 * 该资源不是线程安全的。标记、分配和回滚必须发生在同一线程，并严格遵循后进先出顺序。
 * 回滚只释放存储，不调用放置在资源中的对象析构函数。
 */
class CAORS_API arena_resource final : public memory_resource {
  struct chunk;

public:
  /** @brief 表示资源中一个可回滚的位置。 */
  class marker final {
  public:
    constexpr marker() noexcept = default;

  private:
    friend class arena_resource;

    constexpr marker(const arena_resource* owner, chunk* block, std::size_t offset,
                     std::size_t bytes_in_use, std::size_t depth, std::uint64_t generation,
                     std::uint64_t id, std::uint64_t parent_id) noexcept
        : owner_(owner), chunk_(block), offset_(offset), depth_(depth), generation_(generation),
          id_(id), parent_id_(parent_id), bytes_in_use_(bytes_in_use) {}

    const arena_resource* owner_ = nullptr;
    chunk* chunk_ = nullptr;
    std::size_t offset_ = 0;
    std::size_t depth_ = 0;
    std::uint64_t generation_ = 0;
    std::uint64_t id_ = 0;
    std::uint64_t parent_id_ = 0;
    std::size_t bytes_in_use_ = 0;
  };

  /** @brief 按需从上游申请增长块，上游须活过本实例。 */
  explicit arena_resource(std::size_t initial_capacity = 64 * 1024,
                          memory_resource* upstream = nullptr);
  /** @brief 优先使用借用的初始缓冲区，耗尽后由上游分配。缓冲区须活过本实例。 */
  explicit arena_resource(std::span<std::byte> initial_buffer, memory_resource* upstream = nullptr);
  ~arena_resource() override;

  arena_resource(const arena_resource&) = delete;
  arena_resource& operator=(const arena_resource&) = delete;

  /** @brief 返回上游资源。 */
  [[nodiscard]] memory_resource* upstream_resource() const noexcept;
  /** @brief 返回基础 chunk 容量。 */
  [[nodiscard]] std::size_t initial_capacity() const noexcept;
  /** @brief 创建一个必须按后进先出顺序回滚的标记。 */
  [[nodiscard]] marker mark() noexcept;
  /** @brief 回滚到指定标记；无效或乱序标记在 Debug 构建中触发断言。 */
  void rewind(marker position) noexcept;
  /** @brief 清空工作区并保留所有块以供复用。调用前须结束所有标记并销毁依赖对象。 */
  void reset() noexcept;
  /** @brief 清空工作区并归还所有自有块。借用缓冲区可再次使用，调用条件与 reset 相同。 */
  void release() noexcept;
  /** @brief 返回当前活动标记数量。 */
  [[nodiscard]] std::size_t active_scope_count() const noexcept;
  /** @brief 返回当前资源统计快照。 */
  [[nodiscard]] arena_resource_statistics statistics() const noexcept;
  /** @brief 重置累计统计；当前水位和资源内容保持不变。 */
  void reset_statistics() noexcept;

private:
  struct chunk {
    chunk* next = nullptr;
    void* memory = nullptr;
    std::size_t capacity = 0;
    std::size_t offset = 0;
  };

  [[nodiscard]] void* try_allocate(std::size_t size, std::size_t alignment) noexcept;
  void* do_allocate(std::size_t size, std::size_t alignment) override;
  void do_deallocate(void* ptr, std::size_t size, std::size_t alignment) noexcept override;
  bool do_is_equal(const memory_resource& other) const noexcept override;

  [[nodiscard]] bool try_add_chunk(std::size_t capacity, bool large) noexcept;
  [[nodiscard]] void* try_allocate_from(chunk& target, std::size_t size,
                                        std::size_t alignment) noexcept;
  void rewind_to(chunk& target, std::size_t offset) noexcept;
  void release_all() noexcept;

  memory_resource* upstream_ = nullptr;
  chunk initial_{};
  chunk* tail_ = &initial_;
  chunk* current_ = &initial_;
  std::size_t initial_capacity_ = 0;
  std::size_t next_capacity_ = 0;
  std::size_t active_depth_ = 0;
  std::uint64_t generation_ = 1;
  std::uint64_t marker_sequence_ = 0;
  std::uint64_t active_marker_id_ = 0;
  arena_resource_statistics statistics_{};
};

/** @brief 在析构时将 arena_resource 回滚到构造前位置。 */
class CAORS_API arena_scope final {
public:
  explicit arena_scope(arena_resource& resource) noexcept;
  ~arena_scope();

  arena_scope(const arena_scope&) = delete;
  arena_scope& operator=(const arena_scope&) = delete;
  arena_scope(arena_scope&&) = delete;
  arena_scope& operator=(arena_scope&&) = delete;

  /** @brief 返回本作用域使用的资源。 */
  [[nodiscard]] memory_resource* resource() noexcept;

private:
  arena_resource* resource_ = nullptr;
  arena_resource::marker marker_{};
};

/**
 * @brief 返回当前线程复用的 CAORS 临时内存资源。
 *
 * 仅限当前线程的同步工作，借用不得跨线程或挂起点。返回值在线程退出前有效。跨动态库边界时，优先由
 * host 显式传递资源。
 */
[[nodiscard]] CAORS_API arena_resource& thread_scratch() noexcept;

} // namespace caors::memory
