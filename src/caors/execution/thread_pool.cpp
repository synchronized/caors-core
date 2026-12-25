// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/profiling/profiling.h"

#include "caors/execution/thread_pool.h"

#include "caors/execution/current.h"
#include "caors/execution/detail/bounded_queue.h"
#include "caors/memory/resource.h"
#include "caors/platform/config.h"
#include "scoped_binding.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <system_error>
#if CAORS_HAS_BACKGROUND_THREADS
#include <thread>
#if CAORS_PLATFORM_WINDOWS
#include <windows.h>
#elif CAORS_PLATFORM_LINUX || CAORS_PLATFORM_ANDROID || CAORS_PLATFORM_DARWIN
#include <pthread.h>
#endif
#endif

namespace caors {
namespace {
#if CAORS_HAS_BACKGROUND_THREADS
thread_local const worker_info* active_worker = nullptr;

// POSIX/Linux 含结尾零最多 16 字节。各平台取相同的完整 UTF-8 前缀。
using worker_name = std::array<char, 16>;
worker_name make_worker_name(std::string_view text) noexcept {
  worker_name name{};
  auto count = (std::min)(text.size(), name.size() - 1);
  while (count && count < text.size() && (static_cast<unsigned char>(text[count]) & 0xc0) == 0x80)
    --count;
  if (count)
    std::copy_n(text.data(), count, name.data());
  return name;
}

void set_worker_name(const worker_name& name) noexcept {
  if (name.front() == '\0')
    return;
#if CAORS_PLATFORM_WINDOWS
  wchar_t wide[16]{};
  if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), -1, wide, 16))
    (void)SetThreadDescription(GetCurrentThread(), wide);
#elif CAORS_PLATFORM_DARWIN
  (void)pthread_setname_np(name.data());
#elif CAORS_PLATFORM_LINUX || CAORS_PLATFORM_ANDROID
  (void)pthread_setname_np(pthread_self(), name.data());
#endif
}
#endif
} // namespace

std::optional<worker_info> current_worker() noexcept {
#if CAORS_HAS_BACKGROUND_THREADS
  if (active_worker)
    return *active_worker;
#endif
  return std::nullopt;
}

struct thread_pool::impl {
  caors::memory_resource& resource;
  std::condition_variable wake;
  detail::bounded_queue queue;
#if CAORS_HAS_BACKGROUND_THREADS
  std::mutex join_mutex;
  std::pmr::vector<std::thread> workers;
  const worker_name name;

  impl(thread_pool& pool, const thread_pool_options& options)
      : resource(options.resource), queue(executor_ref{pool}, options.queue_capacity,
                                          options.continuation_capacity, resource, &wake),
        workers(options.worker_count, &resource), name(make_worker_name(options.thread_name)) {
#if CAORS_HAS_EXCEPTIONS
    try {
#endif
      for (std::size_t i = 0; i < workers.size(); ++i) {
        workers[i] = std::thread{[this, worker = worker_info{&pool, i}] {
          detail::scoped_binding context{active_worker, worker};
#if defined(CAORS_PROFILE_TRACY)
          if (name.front())
            CAORS_PROFILE_THREAD(name.data());
#endif
          set_worker_name(name);
          queue.run_worker();
        }};
      }
#if CAORS_HAS_EXCEPTIONS
    } catch (...) {
      join();
      throw;
    }
#endif
  }

  void join() noexcept {
    queue.close();
    std::lock_guard lock{join_mutex};
    for (auto& worker : workers)
      if (worker.joinable())
        worker.join();
  }
#endif
};

thread_pool::thread_pool(const thread_pool_options& options) {
#if CAORS_HAS_BACKGROUND_THREADS
  if (!options.worker_count) {
#if CAORS_HAS_EXCEPTIONS
    throw std::invalid_argument{"thread_pool requires a worker"};
#else
    CAORS_FATAL("thread_pool requires a worker");
#endif
  }
  impl_ = caors::make<impl>(&options.resource, *this, options);
#else
  (void)options;
#if CAORS_HAS_EXCEPTIONS
  throw std::system_error{std::make_error_code(std::errc::operation_not_supported)};
#else
  CAORS_FATAL("background threads unavailable");
#endif
#endif
}

thread_pool::~thread_pool() {
  if (!join())
    CAORS_FATAL("worker cannot destroy its own thread_pool");
  caors::destroy(impl_, &impl_->resource);
}

result<void, submit_error> thread_pool::try_post(work_item&& item) noexcept {
  return impl_->queue.try_post(std::move(item));
}
result<continuation_permit, submit_error> thread_pool::reserve_continuation() noexcept {
  return impl_->queue.reserve_continuation();
}
result<driver_slot, submit_error> thread_pool::reserve_driver(driver_callback&& callback) noexcept {
  return impl_->queue.reserve_driver(std::move(callback));
}
result<executor_lane*, submit_error> thread_pool::create_lane(executor_lane_options options) {
  return impl_->queue.create_lane(options);
}
void thread_pool::set_work_observer(work_observer* observer) noexcept {
  impl_->queue.set_work_observer(observer);
}

void thread_pool::close() noexcept { impl_->queue.close(); }
executor_state thread_pool::state() const noexcept { return impl_->queue.state(); }

bool thread_pool::join() noexcept {
#if CAORS_HAS_BACKGROUND_THREADS
  if (active_worker && active_worker->pool == this)
    return false;
  impl_->join();
#endif
  return true;
}

} // namespace caors
