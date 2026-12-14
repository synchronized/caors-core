// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "boundary.h"
#include "caors/memory/memory_tag.h"

#include "caors/memory/heap.h"

#include <catch2/catch_all.hpp>

#include <array>
#include <barrier>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <new>
#include <thread>

namespace {

enum class probe_tag : std::size_t { untagged, first, second };

// 固定槽位避免观察工具自身分配；释放时同时核对原指针、大小和对齐。
class observed_resource final : public std::pmr::memory_resource {
public:
  std::size_t fail_at = 0;
  std::size_t payload_allocations = 0;
  std::size_t live = 0;
  std::array<std::size_t, 3> bytes_by_tag{};
  std::size_t cross_tag_frees = 0;

  void* allocate_tagged(std::size_t bytes, std::size_t alignment, probe_tag tag) {
    if (bytes >= 256 && ++payload_allocations == fail_at) {
      throw std::bad_alloc{};
    }
    for (auto& slot : slots_) {
      if (!slot.pointer) {
        slot = {std::pmr::new_delete_resource()->allocate(bytes, alignment), bytes, alignment, tag};
        bytes_by_tag[static_cast<std::size_t>(tag)] += bytes;
        ++live;
        return slot.pointer;
      }
    }
    throw std::bad_alloc{};
  }

  void deallocate_tagged(void* pointer, std::size_t bytes, std::size_t alignment, probe_tag tag) {
    for (auto& slot : slots_) {
      if (slot.pointer == pointer && slot.bytes == bytes && slot.alignment == alignment) {
        std::pmr::new_delete_resource()->deallocate(pointer, bytes, alignment);
        // 即使释放方使用另一标签，统计仍归还给分配时的原标签。
        bytes_by_tag[static_cast<std::size_t>(slot.origin)] -= bytes;
        if (slot.origin != tag)
          ++cross_tag_frees;
        slot = {};
        --live;
        return;
      }
    }
    std::abort();
  }

private:
  struct allocation {
    void* pointer{};
    std::size_t bytes{};
    std::size_t alignment{};
    probe_tag origin{};
  };
  std::array<allocation, 16> slots_{};
  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    return allocate_tagged(bytes, alignment, probe_tag::untagged);
  }
  void do_deallocate(void* pointer, std::size_t bytes, std::size_t alignment) override {
    deallocate_tagged(pointer, bytes, alignment, probe_tag::untagged);
  }
  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }
};

// 两个 PMR 视图都把分配交给同一资源，因此能替对方释放。
class equivalent_view final : public std::pmr::memory_resource {
public:
  equivalent_view(observed_resource& backend, probe_tag tag) : backend_(backend), tag_(tag) {}

private:
  void* do_allocate(std::size_t size, std::size_t alignment) override {
    return backend_.allocate_tagged(size, alignment, tag_);
  }
  void do_deallocate(void* ptr, std::size_t size, std::size_t alignment) override {
    backend_.deallocate_tagged(ptr, size, alignment, tag_);
  }
  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    auto* view = dynamic_cast<const equivalent_view*>(&other);
    return view && &view->backend_ == &backend_;
  }
  observed_resource& backend_;
  probe_tag tag_;
};
} // namespace

TEST_CASE("P02 - equivalent resources exchange DLL buffers without exchanging allocators") {
  using namespace pmr_probe;
  observed_resource backend;
  equivalent_view first(backend, probe_tag::first);
  equivalent_view second(backend, probe_tag::second);
  observed_resource separate_backend;
  equivalent_view foreign(separate_backend, probe_tag::first);
  REQUIRE(first == second);
  CHECK(first != foreign);
  {
    auto a = make_allocated_rows(caors::allocator<entry>{first});
    allocated_rows b{caors::allocator<entry>{second}};
    const auto* original = a.data();
    const auto before = backend.bytes_by_tag;
    CHECK(before[static_cast<std::size_t>(probe_tag::first)] >= 768);
    a.swap(b);
    CHECK(backend.bytes_by_tag == before);
    CHECK(a.get_allocator().resource() == &first);
    CHECK(b.get_allocator().resource() == &second);
    CHECK(b.data() == original);
    REQUIRE(b.size() == 1);
    CHECK(b.front().first.get_allocator().resource() == &first);
  }
  CHECK(backend.live == 0);
  CHECK(backend.cross_tag_frees > 0);
  CHECK(backend.bytes_by_tag == std::array<std::size_t, 3>{});
}

TEST_CASE("P02 - Base allocator respects object alignment and propagates payload failure") {
  struct alignas(128) aligned_value {
    std::byte value{};
  };
  observed_resource resource;
  {
    std::vector<aligned_value, pmr_probe::allocator<aligned_value>> values{
        pmr_probe::allocator<aligned_value>{resource}};
    values.resize(3);
    CHECK(reinterpret_cast<std::uintptr_t>(values.data()) % alignof(aligned_value) == 0);
  }
  CHECK(resource.live == 0);
  observed_resource failing;
  failing.fail_at = 2;
  REQUIRE_THROWS_AS(pmr_probe::make_allocated_rows(pmr_probe::allocator<pmr_probe::entry>{failing}),
                    std::bad_alloc);
  CHECK(failing.live == 0);
}

TEST_CASE("P02 - Base allocator propagates into pairs and preserves assignment resources") {
  using namespace pmr_probe;
  using traits = std::allocator_traits<caors::allocator<entry>>;
  static_assert(!traits::propagate_on_container_copy_assignment::value);
  static_assert(!traits::propagate_on_container_move_assignment::value);
  static_assert(!traits::propagate_on_container_swap::value);
  static_assert(!traits::is_always_equal::value);
  observed_resource a;
  observed_resource b;
  {
    const auto verify = [](const allocated_rows& list, std::pmr::memory_resource* resource) {
      REQUIRE(list.size() == 1);
      CHECK(list.get_allocator().resource() == resource);
      CHECK(list.front().first.get_allocator().resource() == resource);
      CHECK(list.front().second.get_allocator().resource() == resource);
      CHECK(list.front().first.size() == 256);
      CHECK(list.front().second.size() == 512);
    };
    auto original = make_allocated_rows(caors::allocator<entry>{a});
    verify(original, &a);
    // 改变标准默认资源，验证隐式复制仍选择库固定资源。先恢复，再运行断言。
    struct restore_default {
      std::pmr::memory_resource* previous;
      ~restore_default() { std::pmr::set_default_resource(previous); }
    };
    auto [copy, from_dll] = [&] {
      restore_default restore{std::pmr::set_default_resource(&b)};
      return std::pair{allocated_rows(original), make_default_rows()};
    }();
    verify(copy, &caors::default_resource());
    verify(from_dll, &caors::default_resource());
    allocated_rows specified(original, caors::allocator<entry>{b});
    verify(specified, &b);
    auto moved = std::move(original);
    verify(moved, &a);
    specified = moved;
    verify(specified, &b);
    specified = std::move(moved);
    verify(specified, &b);
  }
  CHECK(a.live == 0);
  CHECK(b.live == 0);
}

TEST_CASE("P02 - host releases nested PMR allocations made in shared library") {
  observed_resource resource;
  {
    const auto rows = pmr_probe::make_rows(resource);
    REQUIRE(rows.size() == 1);
    CHECK(rows.get_allocator().resource() == &resource);
    CHECK(rows.front().first.get_allocator().resource() == &resource);
    CHECK(rows.front().second.get_allocator().resource() == &resource);
    CHECK(rows.front().first.size() == 256);
    CHECK(rows.front().second.size() == 512);
    REQUIRE(resource.live >= 3);
  }
  CHECK(resource.live == 0);
  const auto attempts = resource.payload_allocations;
  REQUIRE(attempts >= 2);
  for (std::size_t fail_at = 1; fail_at <= attempts; ++fail_at) {
    observed_resource failing;
    failing.fail_at = fail_at;
    REQUIRE_THROWS_AS(pmr_probe::make_rows(failing), std::bad_alloc);
    CHECK(failing.live == 0);
  }
}

TEST_CASE("P02 - DLL returns a block borrowing the host's standard resource") {
  observed_resource host;
  auto block = pmr_probe::make_resource_block(host);
  REQUIRE(block.resource() == &host);
  REQUIRE(block.size() == 320);
  REQUIRE(block.alignment() == 128);
  REQUIRE(host.live == 1);
  block.reset();
  CHECK(host.live == 0);
}

TEST_CASE("P02 - move assignment retains the destination resource across the boundary") {
  observed_resource source_resource;
  observed_resource destination_resource;
  {
    auto source = pmr_probe::make_rows(source_resource);
    pmr_probe::rows destination{&destination_resource};
    destination = std::move(source);
    REQUIRE(destination.size() == 1);
    CHECK(destination.get_allocator().resource() == &destination_resource);
    CHECK(destination.front().first.get_allocator().resource() == &destination_resource);
    CHECK(destination.front().second.get_allocator().resource() == &destination_resource);
    CHECK(destination.front().first.size() == 256);
    CHECK(destination.front().second.size() == 512);
  }
  CHECK(source_resource.live == 0);
  CHECK(destination_resource.live == 0);
}

TEST_CASE("内存标签在宿主和 DLL 共享编号，交换不改变原始分配归属", "[base]") {
  using namespace caors;
  const auto first = register_memory_tag("caors.test.pmr.named.producer");
  const auto second = register_memory_tag("caors.test.pmr.named.host");
  const auto before = statistics(first);
  const auto other_before = statistics(second);
  REQUIRE(first != second);
  REQUIRE(resource(first) == resource(second));
  REQUIRE(default_resource() == resource(first));
  CHECK_FALSE(resource(first) == *std::pmr::new_delete_resource());
  CHECK(&resource(register_memory_tag({})) == &default_resource());
  {
    std::string name = "caors.test.pmr.named.producer";
    auto rows = pmr_probe::make_tagged_rows(name);
    name.clear();
    REQUIRE(rows.get_allocator().resource() == &resource(first));
    pmr_probe::allocated_rows receiver{pmr_probe::allocator<pmr_probe::entry>{resource(second)}};
    const auto* original = rows.data();
    const auto live = statistics(first).live_bytes;
    REQUIRE(live >= before.live_bytes + 768);
    receiver.swap(rows);
    CHECK(receiver.data() == original);
    CHECK(receiver.get_allocator().resource() == &resource(second));
    CHECK(receiver.front().first.get_allocator().resource() == &resource(first));
    CHECK(statistics(first).live_bytes == live);
  }
  const auto after = statistics(first);
  CHECK(after.live_bytes == before.live_bytes);
  CHECK(after.allocation_count - before.allocation_count ==
        after.deallocation_count - before.deallocation_count);
  CHECK(statistics(second).live_bytes == other_before.live_bytes);
}

TEST_CASE("宿主与 DLL 竞争最后一个内存标签名额") {
  using namespace caors;
  const auto before = memory_tag_table_statistics();
  struct restore_limits {
    memory_tag_limits saved;
    ~restore_limits() { (void)set_memory_tag_limits(saved); }
  } restore{before.limits};
  REQUIRE_FALSE(set_memory_tag_limits(
      {static_cast<std::uint32_t>(before.entries + 1), before.limits.max_name_bytes}));
  std::barrier start{2};
  constexpr std::string_view host_name = "quota.race.host";
  constexpr std::string_view dll_name = "quota.race.dll";
  caors::result<memory_tag, std::error_code> remote{memory_tag{}};
  std::jthread worker([&] {
    start.arrive_and_wait();
    remote = pmr_probe::try_tag(dll_name);
  });
  start.arrive_and_wait();
  const auto local = try_register_memory_tag(host_name);
  worker.join();

  REQUIRE(static_cast<bool>(local) != static_cast<bool>(remote));
  const auto winner = local ? host_name : dll_name;
  const auto id = local ? *local : *remote;
  CHECK((local ? remote.error() : local.error()) == std::errc::no_buffer_space);
  CHECK(pmr_probe::try_tag(winner).value() == id);
  CHECK(register_memory_tag(winner) == id);
  CHECK(pmr_probe::tag_name(id) == winner);
  CHECK(pmr_probe::tag_name(id).data() == memory_tag_name(id).data());
  CHECK(pmr_probe::try_tag({}).value() == memory_tag{});
  CHECK(memory_tag_table_statistics().entries == before.entries + 1);
}

TEST_CASE("内存标签支持跨线程过对齐释放，拒绝溢出后余额不变", "[base]") {
  using namespace caors;
  const auto source = register_memory_tag("caors.test.pmr.thread.source");
  const auto releasing = register_memory_tag("caors.test.pmr.thread.release");
  auto& from = resource(source);
  auto& to = resource(releasing);
  const auto before = statistics(source);
  const auto other = statistics(releasing);
  void* block = from.allocate(301, 256);
  CHECK(reinterpret_cast<std::uintptr_t>(block) % 256 == 0);
  CHECK(statistics(source).live_bytes == before.live_bytes + 301);
  std::thread([&to, block] { to.deallocate(block, 301, 256); }).join();
  void* empty = from.allocate(0, 64);
  to.deallocate(empty, 0, 64);
  REQUIRE_THROWS_AS((void)from.allocate(std::numeric_limits<std::size_t>::max(), 256),
                    std::bad_alloc);
  const auto after = statistics(source);
  CHECK(after.live_bytes == before.live_bytes);
  CHECK(after.peak_bytes >= before.live_bytes + 301);
  CHECK(after.allocation_count == before.allocation_count + 2);
  CHECK(after.deallocation_count == before.deallocation_count + 2);
  CHECK(statistics(releasing).deallocation_count == other.deallocation_count);
}

TEST_CASE("并发普通堆和跨标签 PMR 释放累计到原标签") {
  using namespace caors;
  const auto origin = register_memory_tag("counter.concurrent.origin");
  const auto peer = register_memory_tag("counter.concurrent.peer");
  const auto before = statistics(origin);
  const auto peer_before = statistics(peer);
  auto& from = resource(origin);
  auto& to = resource(peer);
  constexpr unsigned thread_count = 4;
  constexpr unsigned iterations = 512;
  std::barrier start{thread_count};
  {
    std::array<std::jthread, thread_count> workers;
    for (auto& worker : workers) {
      worker = std::jthread([&] {
        start.arrive_and_wait();
        for (unsigned i = 0; i < iterations; ++i) {
          heap_deallocate(heap_allocate(0, 8, origin));
          to.deallocate(from.allocate(16, 8), 16, 8);
        }
      });
    }
  }
  const auto after = statistics(origin);
  constexpr auto operations = 2 * iterations * thread_count;
  CHECK(after.allocation_count == before.allocation_count + operations);
  CHECK(after.deallocation_count == before.deallocation_count + operations);
  CHECK(after.live_bytes == before.live_bytes);
  CHECK(statistics(peer).deallocation_count == peer_before.deallocation_count);
}

TEST_CASE("DLL 普通堆分配由宿主线程释放并记回原标签") {
  const auto tag = caors::register_memory_tag("caors.test.heap.dll");
  const auto before = caors::statistics(tag);
  auto* ptr = pmr_probe::make_heap_block(513, tag);
  REQUIRE(ptr != nullptr);
  CHECK(reinterpret_cast<std::uintptr_t>(ptr) % 128 == 0);
  CHECK(caors::statistics(tag).live_bytes == before.live_bytes + 513);
  std::thread worker{[ptr] { caors::heap_deallocate(ptr); }};
  worker.join();
  const auto after = caors::statistics(tag);
  CHECK(after.live_bytes == before.live_bytes);
  CHECK(after.deallocation_count == before.deallocation_count + 1);
}

TEST_CASE("DLL 与宿主并发驻留同名时共享不可变字节") {
  constexpr std::string_view text = "caors.test.pmr.concurrent.shared.name";
  caors::result<caors::string_name> remote;
  std::barrier start{2};
  std::jthread worker{[&] {
    start.arrive_and_wait();
    remote = pmr_probe::intern_name(text);
  }};
  start.arrive_and_wait();
  const auto local = caors::string_name::intern(text);
  worker.join();
  REQUIRE(remote);
  REQUIRE(*remote == local);
  CHECK(remote->view().data() == local.view().data());
  CHECK(caors::string_name::find(text) == *remote);
  const auto used = caors::string_name::statistics();
  struct restore_limits {
    caors::name_limits limits;
    ~restore_limits() { (void)caors::string_name::set_limits(limits); }
  } reset{used.limits};
  REQUIRE(caors::string_name::set_limits({used.entries, used.text_bytes}).ok());
  REQUIRE(pmr_probe::intern_name(text).value() == local);
  auto denied = pmr_probe::intern_name("caors.test.dll.over.limit");
  REQUIRE_FALSE(denied);
  CHECK(denied.error().code() == std::errc::no_buffer_space);
  CHECK_FALSE(caors::string_name::find("caors.test.dll.over.limit"));
}

TEST_CASE("small_vector 的 DLL 溢出缓冲区可在等价宿主资源释放") {
  using namespace pmr_probe;
  observed_resource backend;
  equivalent_view first(backend, probe_tag::first);
  equivalent_view second(backend, probe_tag::second);
  {
    auto rows = make_inline_rows(first);
    const auto* original = rows.data();
    inline_rows target(second);
    target = std::move(rows);
    CHECK(target.resource() == &second);
    CHECK(target.data() == original);
    REQUIRE(target.size() == 2);
    CHECK(target.back().second.size() == 256);
    CHECK(target.back().second.get_allocator().resource() == &first);
  }
  CHECK(backend.live == 0);
  CHECK(backend.cross_tag_frees > 0);
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("small_vector 跨资源移动遇到分配失败后可再次使用") {
  using namespace pmr_probe;
  observed_resource source_resource;
  observed_resource target_resource;
  {
    auto source = make_inline_rows(source_resource);
    inline_rows target(target_resource);
    target.emplace_back("old", "row");
    target_resource.fail_at = 1;
    CHECK_THROWS_AS(target = std::move(source), std::bad_alloc);
    CHECK(target.resource() == &target_resource);
    CHECK(target.empty());
    target.emplace_back("after", "failure");
    CHECK(target.front().second == "failure");
  }
  CHECK(source_resource.live == 0);
  CHECK(target_resource.live == 0);
}
#endif

TEST_CASE("宿主调用并释放 DLL 构造的不可移动回调", "[core]") {
  observed_resource resource;
  int destructions = 0;
  auto source = pmr_probe::make_callback(resource, destructions);
  REQUIRE(resource.live == 1);
  auto callback = std::move(source);
  REQUIRE_FALSE(source);
  CHECK(callback() == 1);
  CHECK(callback() == 2);
  callback.reset();
  CHECK(destructions == 1);
  CHECK(resource.live == 0);
}

TEST_CASE("DLL 冻结后宿主持有切片并归还整份额度", "[memory][core]") {
  caors::memory_budget budget{64};
  auto slice = pmr_probe::make_slice(budget);
  REQUIRE(slice.view().size() == 1);
  CHECK(slice.view().front() == std::byte{42});
  // DLL 取得过可写指针，冻结复制只保留两个有效字节。
  CHECK(budget.used() == 2);
  slice = {};
  CHECK(budget.used() == 0);
}
