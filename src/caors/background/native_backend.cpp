// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "backend.h"

#include <cstring>
#include <thread>

namespace caors::background::detail {
struct native_driver final : driver {
  executor_ref executor;
  memory_budget& budget;
  const std::thread::id host = std::this_thread::get_id();

  native_driver(executor_ref ex, memory_budget& b) : executor(ex), budget(b) {}
  service_status status() const noexcept override { return service_status::ready; }
  bool valid(const operation& op) const noexcept override {
    return (op.mode == output_mode::preallocated && op.compute && !op.compute_owned) ||
           (op.mode == output_mode::owned && !op.compute && op.compute_owned);
  }
  void compute_owned(work& r) noexcept {
    const auto limit = r.out.charge_.size();
    auto bytes = r.owned_fn(std::as_const(r.input).view(), limit);
    if (!bytes) {
      r.error = compute_error{compute_errc::operation_failed, caors::submit_error::invalid,
                              bytes.error()};
      return;
    }
    const auto head = bytes->prefix_size_;
    if (!detail::owned_access::valid(*bytes, limit)) {
      r.error = compute_error{compute_errc::invalid_output};
      return;
    }
    if (!head) {
      r.out.owned_ = std::move(bytes->data_);
      r.out.size_ = bytes->size_;
      return;
    }
    // 拼接时两块存储短暂共存，释放原块后才能归还额外额度。
    const auto total = head + bytes->size_;
    auto extra = budget.try_reserve(total);
    if (!extra) {
      r.error = compute_error{compute_errc::budget_exhausted};
      return;
    }
    if (!r.out.data_.try_reserve(total)) {
      r.error = compute_error{compute_errc::out_of_memory};
      return;
    }
    r.out.data_.resize_uninitialized(total);
    std::memcpy(r.out.data_.data(), bytes->prefix_.data(), head);
    if (bytes->size_)
      std::memcpy(r.out.data_.data() + head, bytes->data_.get(), bytes->size_);
    bytes->data_.reset();
  }

  void dispatch(work& r) noexcept override {
    // 执行器可能内联执行。只写回请求，终态统一由宿主发布。
    auto posted = executor.try_post(work_item{[this, &r]() noexcept {
      if (std::this_thread::get_id() == host) {
        r.error = compute_error{compute_errc::wrong_thread};
      } else if (r.owned_fn) {
        compute_owned(r);
      } else {
        auto n = r.fn(std::as_const(r.input).view(), r.out.data_.view());
        if (!n)
          r.error = compute_error{compute_errc::operation_failed, caors::submit_error::invalid,
                                  n.error()};
        else if (*n > r.out.data_.size())
          r.error = compute_error{compute_errc::invalid_output};
        else
          r.out.data_.resize_uninitialized(*n);
      }
      // 发布后不再访问请求或服务。宿主取得回执前禁止复用槽位。
      r.returned.store(true, std::memory_order_release);
    }});
    if (!posted)
      r.rejected = posted.error();
  }

  bool poll(work& r) noexcept override { return r.returned.load(std::memory_order_acquire); }
  void close() noexcept override {}
};

std::unique_ptr<driver> make_driver(const native_backend& config, module, memory_budget& budget) {
  return std::make_unique<native_driver>(config.executor, budget);
}
} // namespace caors::background::detail
