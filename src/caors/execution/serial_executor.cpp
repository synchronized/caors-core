// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/serial_executor.h"

namespace caors::execution {

serial_executor::serial_executor(executor_ref backend, std::size_t queue_capacity,
                                 continuation_slots continuation_capacity,
                                 caors::memory::memory_resource& resource)
    : backend_(backend), queue_(executor_ref{*this}, queue_capacity, continuation_capacity,
                                resource, nullptr, &backend_) {}

serial_executor::~serial_executor() = default;

result<void, submit_error> serial_executor::try_post(work_item&& item) noexcept {
  return queue_.try_post(std::move(item));
}
result<continuation_permit, submit_error> serial_executor::reserve_continuation() noexcept {
  return queue_.reserve_continuation();
}
void serial_executor::set_work_observer(work_observer* observer) noexcept {
  queue_.set_work_observer(observer);
}

void serial_executor::close() noexcept { queue_.close(); }
executor_state serial_executor::state() const noexcept { return queue_.state(); }

} // namespace caors::execution
