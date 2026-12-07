// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/serial_executor.h"

namespace caors::execution {

serial_executor::serial_executor(executor_ref backend, std::size_t queue_capacity,
                                 std::size_t continuation_capacity,
                                 caors::memory::memory_resource& resource)
    : dispatch_{backend, std::pmr::vector<continuation_permit>(continuation_capacity, &resource)},
      queue_(executor_ref{*this}, queue_capacity, continuation_capacity, resource, nullptr,
             &dispatch_) {}

serial_executor::~serial_executor() = default;

result<void, submit_error> serial_executor::try_post(work_item&& item) noexcept {
  return queue_.try_post(std::move(item));
}
result<continuation_permit, submit_error> serial_executor::reserve_continuation() noexcept {
  return queue_.reserve_continuation();
}
void serial_executor::close() noexcept { queue_.close(); }
executor_state serial_executor::state() const noexcept { return queue_.state(); }

} // namespace caors::execution
