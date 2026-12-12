// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"

#include "caors/execution/detail/bounded_queue.h"
#include "caors/memory/resource.h"
#include <limits>

namespace caors::execution {

manual_executor::manual_executor(std::size_t queue_capacity,
                                 continuation_slots continuation_capacity,
                                 caors::memory::memory_resource& resource)
    : queue_(caors::make<detail::bounded_queue>(&resource, executor_ref{*this}, queue_capacity,
                                                continuation_capacity, resource),
             queue_deleter{&resource}) {}

void manual_executor::queue_deleter::operator()(detail::bounded_queue* queue) const noexcept {
  caors::destroy(queue, resource);
}

manual_executor::~manual_executor() = default;

result<void, submit_error> manual_executor::try_post(work_item&& item) noexcept {
  return queue_->try_post(std::move(item));
}
result<continuation_permit, submit_error> manual_executor::reserve_continuation() noexcept {
  return queue_->reserve_continuation();
}
result<driver_slot, submit_error>
manual_executor::reserve_driver(driver_callback&& callback) noexcept {
  return queue_->reserve_driver(std::move(callback));
}
result<executor_lane*, submit_error> manual_executor::create_lane(executor_lane_options options) {
  return queue_->create_lane(options);
}
void manual_executor::set_work_observer(work_observer* observer) noexcept {
  queue_->set_work_observer(observer);
}

void manual_executor::close() noexcept { queue_->close(); }
executor_state manual_executor::state() const noexcept { return queue_->state(); }

std::size_t manual_executor::poll() noexcept {
  return poll_n((std::numeric_limits<std::size_t>::max)());
}

std::size_t manual_executor::poll_n(std::size_t count) noexcept {
  return queue_->poll_batch(count, nullptr);
}

std::size_t manual_executor::poll_for(std::chrono::steady_clock::duration budget) noexcept {
  return queue_->poll_batch((std::numeric_limits<std::size_t>::max)(), &budget);
}

} // namespace caors::execution
