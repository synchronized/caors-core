// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <memory_resource>
#include <new>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
#include <cerrno>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace {
void check(bool ok, const char* what) {
  if (!ok) {
    std::fprintf(stderr, "P11: %s\n", what);
    std::exit(EXIT_FAILURE);
  }
}

// 仅用于原型。释放失败时保留基址和大小，供显式重试。
struct reservation {
  std::byte* base{};
  std::size_t size{};
  reservation() = default;
  reservation(const reservation&) = delete;
  reservation& operator=(const reservation&) = delete;

  bool release() noexcept {
    if (!base)
      return true;
#if defined(_WIN32)
    if (!VirtualFree(base, 0, MEM_RELEASE))
      return false;
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
    if (munmap(base, size) != 0)
      return false;
#endif
    base = nullptr;
    size = 0;
    return true;
  }

  ~reservation() { check(release(), "析构释放失败"); }
};

std::error_code reserve(reservation& region, std::size_t size) {
#if defined(_WIN32)
  auto ptr = VirtualAlloc(nullptr, size, MEM_RESERVE, PAGE_NOACCESS);
  if (!ptr)
    return {static_cast<int>(GetLastError()), std::system_category()};
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
  auto ptr = mmap(nullptr, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (ptr == MAP_FAILED)
    return {errno, std::generic_category()};
#else
  return std::make_error_code(std::errc::operation_not_supported);
#endif
#if defined(_WIN32) || (defined(__linux__) && !defined(__EMSCRIPTEN__))
  region.base = static_cast<std::byte*>(ptr);
  region.size = size;
  return {};
#endif
}

#if defined(_WIN32) || (defined(__linux__) && !defined(__EMSCRIPTEN__))
std::size_t page_size() {
#ifdef _WIN32
  SYSTEM_INFO info{};
  GetSystemInfo(&info);
  return info.dwPageSize;
#else
  const auto value = sysconf(_SC_PAGESIZE);
  check(value > 0, "读取页大小");
  return static_cast<std::size_t>(value);
#endif
}

bool commit(std::byte* page, std::size_t size) {
#ifdef _WIN32
  return VirtualAlloc(page, size, MEM_COMMIT, PAGE_READWRITE) == page;
#else
  return mprotect(page, size, PROT_READ | PROT_WRITE) == 0;
#endif
}

enum class decommit_result { complete, revoke_failed, discard_failed };

decommit_result decommit(std::byte* page, std::size_t size) {
#ifdef _WIN32
  return VirtualFree(page, size, MEM_DECOMMIT) ? decommit_result::complete
                                               : decommit_result::revoke_failed;
#else
  if (mprotect(page, size, PROT_NONE) != 0)
    return decommit_result::revoke_failed;
  if (madvise(page, size, MADV_DONTNEED) != 0)
    return decommit_result::discard_failed;
  return decommit_result::complete;
#endif
}

enum class page_state { absent, inaccessible, writable, other };

// 独立查询操作系统页表映射，避免用原型自己的状态来证明操作成功。
page_state inspect(std::byte* page) {
#ifdef _WIN32
  MEMORY_BASIC_INFORMATION info{};
  check(VirtualQuery(page, &info, sizeof(info)) == sizeof(info), "查询区域");
  if (info.State == MEM_FREE)
    return page_state::absent;
  if (info.State == MEM_RESERVE)
    return page_state::inaccessible;
  return info.State == MEM_COMMIT && info.Protect == PAGE_READWRITE ? page_state::writable
                                                                    : page_state::other;
#else
  auto* maps = std::fopen("/proc/self/maps", "r");
  check(maps != nullptr, "打开进程映射");
  char line[1024];
  page_state state = page_state::absent;
  const auto addr = reinterpret_cast<std::uintptr_t>(page);
  while (std::fgets(line, sizeof(line), maps)) {
    unsigned long long first{}, last{};
    char perms[5]{};
    if (std::sscanf(line, "%llx-%llx %4s", &first, &last, perms) != 3 || addr < first ||
        addr >= last)
      continue;
    if (perms[0] == 'r' && perms[1] == 'w')
      state = page_state::writable;
    else if (perms[0] == '-' && perms[1] == '-' && perms[2] == '-')
      state = page_state::inaccessible;
    else
      state = page_state::other;
    break;
  }
  check(!std::ferror(maps), "读取进程映射");
  std::fclose(maps);
  return state;
#endif
}

#if defined(__linux__) && !defined(__EMSCRIPTEN__)
void test_native_partial_commit() {
  const auto page = page_size();
  reservation region;
  check(!reserve(region, 2 * page), "保留连续两页");
  auto* tail = region.base + page;
  // 仅替换本原型拥有的尾页，使它拒绝增加写权限；两页始终有映射。
  const int fd = open("/dev/zero", O_RDONLY | O_CLOEXEC);
  check(fd >= 0, "打开只读后备文件");
  check(mmap(tail, page, PROT_NONE, MAP_SHARED | MAP_FIXED, fd, 0) == tail, "设置只读尾页");
  check(close(fd) == 0, "关闭映射已持有的后备文件");
  check(!commit(region.base, region.size) && errno == EACCES, "跨两页提交遇到只读尾页");
  check(inspect(region.base) == page_state::writable && inspect(tail) == page_state::inaccessible,
        "单次提交失败后第一页已可写，第二页仍不可访问");
  check(region.release(), "部分提交后整段释放");
}
#endif

// 仅用于验证任务内 PMR 容器。区域的所有者比资源和容器活得更久。
using page_operation = bool (*)(std::byte*, std::size_t);
bool discard_pages(std::byte* start, std::size_t size) {
  return decommit(start, size) == decommit_result::complete;
}

class task_arena final : public std::pmr::memory_resource {
public:
  task_arena(reservation& region, std::size_t page, page_operation grow = commit,
             page_operation shrink = discard_pages)
      : region_(region), page_(page), grow_(grow), shrink_(shrink) {}

  std::size_t used() const noexcept { return used_; }
  bool stopped() const noexcept { return stopped_; }

  // 调用方已销毁标记之后的对象并结束借用，trim 只触及整页空闲尾部。
  bool rewind_and_trim(std::size_t mark) {
    if (stopped_ || mark > used_)
      return false;
    used_ = mark;
    const auto keep = page_end(mark);
    if (keep == committed_)
      return true;
    if (!shrink_(region_.base + keep, committed_ - keep)) {
      stopped_ = true;
      return false;
    }
    committed_ = keep;
    return true;
  }

private:
  std::size_t page_end(std::size_t end) const noexcept {
    const auto remainder = end % page_;
    return remainder == 0 ? end : end + (page_ - remainder);
  }

  void* do_allocate(std::size_t size, std::size_t alignment) override {
    if (stopped_)
      throw std::bad_alloc{};
    auto available = region_.size - used_;
    void* ptr = region_.base + used_;
    if (!size)
      size = 1;
    if (!std::align(alignment, size, ptr, available))
      throw std::bad_alloc{};
    const auto end = region_.size - available + size;
    if (end > committed_) {
      // 保留区大小是整页倍数；此次提交从未包含已交给容器的页面。
      const auto next = page_end(end);
      if (!grow_(region_.base + committed_, next - committed_)) {
        stopped_ = true;
        throw std::bad_alloc{};
      }
      committed_ = next;
    }
    used_ = end;
    return ptr;
  }
  void do_deallocate(void*, std::size_t, std::size_t) noexcept override {}
  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }

  reservation& region_;
  std::size_t page_;
  page_operation grow_;
  page_operation shrink_;
  std::size_t used_{};
  std::size_t committed_{};
  bool stopped_{};
};

template <page_operation apply> bool fail_after_first_page(std::byte* start, std::size_t size) {
  const auto page = page_size();
  if (size <= page)
    return apply(start, size);
  check(apply(start, page), "注入前完成一页原生操作");
  return false;
}

template <typename F> void expect_bad_alloc(F action) {
  try {
    action();
  } catch (const std::bad_alloc&) {
    return;
  }
  check(false, "预期的分配失败未发生");
}

void test_task_arena(bool fail_trim) {
  const auto page = page_size();
  reservation region;
  check(!reserve(region, 6 * page), "保留任务工作区");
  task_arena arena(region, page, fail_trim ? commit : fail_after_first_page<commit>,
                   fail_trim ? fail_after_first_page<discard_pages> : discard_pages);
  int destroyed = 0;
  struct item {
    int* destroyed;
    int value;
    ~item() { ++*destroyed; }
  };
  {
    std::pmr::vector<item> items(&arena);
    items.reserve(1);
    items.emplace_back(&destroyed, 42);
    const auto* old = items.data();
    const auto capacity = items.capacity();
    const auto mark = arena.used();
    expect_bad_alloc([&] { (void)arena.allocate(7 * page); });
    check(!arena.stopped() && arena.used() == mark, "超出预留容量后可继续分配");
    // 同一任务的另一个容器可以正常增长，共用 reservation。
    {
      std::pmr::vector<std::byte> scratch(&arena);
      scratch.resize(page);
      check(!arena.stopped() && items[0].value == 42, "正常跨页增长");
    }
    check(arena.rewind_and_trim(mark), "归还未被存量对象占用的整页");
    if (fail_trim) {
      {
        std::pmr::vector<std::byte> scratch(&arena);
        scratch.resize(3 * page);
      }
      check(!arena.rewind_and_trim(mark), "回收中途失败");
      check(inspect(region.base + page) == page_state::inaccessible &&
                inspect(region.base + 2 * page) == page_state::writable,
            "回收后真实尾页权限");
    } else {
      expect_bad_alloc([&] { items.reserve(3 * page / sizeof(item)); });
      check(inspect(region.base + page) == page_state::writable &&
                inspect(region.base + 2 * page) == page_state::inaccessible,
            "扩容后真实尾页权限");
    }
    check(arena.stopped() && arena.used() == mark, "封停后不发布新的存储");
    expect_bad_alloc([&] { (void)arena.allocate(1); });
    check(!arena.rewind_and_trim(0), "封停后拒绝后续页操作");
    check(items.size() == 1 && items.capacity() == capacity && items.data() == old &&
              items.front().value == 42 && destroyed == 0,
          "原容器的元素、地址和容量均有效");
    items.front().value = 43;
  }
  check(destroyed == 1, "已有对象恰好析构一次");
  auto* base = region.base;
  check(region.release() && inspect(base) == page_state::absent, "容器结束后整段释放");
}

void test_native() {
  const auto page = page_size();
  reservation region;
  check(static_cast<bool>(reserve(region, 0)) && !region.base, "保留失败不产生所有权");
  check(!reserve(region, page * 3), "保留三页");
  auto* live = region.base;
  auto* first = live + page;
  auto* second = first + page;
  check(inspect(live) == page_state::inaccessible, "初始页不可访问");
  check(commit(live, page), "提交存量页");
  live[0] = std::byte{42};

  // 在第二次系统调用之前注入失败，确定性地制造尾部只完成一页的情形。
  auto apply_tail = [&](auto operation, std::size_t fail_at) {
    std::size_t done = 0;
    while (done != 2 && done != fail_at && operation(first + done * page, page))
      ++done;
    return done;
  };
  check(apply_tail(commit, 1) == 1, "扩容在第二页前中断");
  check(inspect(first) == page_state::writable && inspect(second) == page_state::inaccessible,
        "扩容中断后的实际页权限");
  check(commit(second, page), "完成第二页提交");
  first[0] = std::byte{1};
  second[0] = std::byte{2};
  const auto discard = [](std::byte* ptr, std::size_t n) {
    return decommit(ptr, n) == decommit_result::complete;
  };
  check(apply_tail(discard, 1) == 1, "回收在第二页前中断");
  check(inspect(first) == page_state::inaccessible && inspect(second) == page_state::writable &&
            second[0] == std::byte{2},
        "回收中断后的实际页权限和剩余内容");

#ifdef _WIN32
  check(!VirtualFree(live, page, MEM_RELEASE), "拒绝带非零长度的整段释放");
  check(inspect(second) == page_state::writable, "释放参数错误后仍持有原映射");
#else
  // Linux 拒绝对锁定页使用 MADV_DONTNEED，但之前撤销的访问权限已经生效。
  check(mlock(second, page) == 0, "锁定单页以触发真实回收错误");
  check(decommit(second, page) == decommit_result::discard_failed, "撤权后丢弃失败");
  check(inspect(second) == page_state::inaccessible, "丢弃失败后该页仍不可访问");
  check(munlock(second, page) == 0, "解除单页锁定");
  check(discard(second, page), "解除锁定后重试回收");
#endif
  check(inspect(live) == page_state::writable && live[0] == std::byte{42},
        "尾部失败保留已有对象的数据和权限");
  check(region.release(), "显式释放整个区域");
  check(inspect(live) == page_state::absent && inspect(second) == page_state::absent,
        "首尾均已解除映射");
  check(!region.base && !region.size && region.release(), "重复释放空所有者");
}
#endif
} // namespace

int main() {
#if defined(_WIN32) || (defined(__linux__) && !defined(__EMSCRIPTEN__))
  test_native();
  test_task_arena(false);
  test_task_arena(true);
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
  test_native_partial_commit();
#endif
#else
  reservation region;
  check(reserve(region, 65536) == std::errc::operation_not_supported && !region.base &&
            !region.size,
        "不支持的平台显式返回错误");
#endif
}
