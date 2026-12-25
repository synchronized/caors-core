// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "backend.h"
#include "caors/platform/detection.h"

#if CAORS_PLATFORM_WEB
#include "web.h"
#include <limits>
#endif

namespace caors::background::detail {
#if CAORS_PLATFORM_WEB
struct web_driver final : driver {
  bool stopped{true};
  std::string url;
  unsigned timeout;
  web_driver(const web_backend& config, module definition)
      : url(config.worker_directory), timeout(config.timeout_ms) {
    if (!config.timeout_ms || config.timeout_ms > INT32_MAX || definition.worker.empty() ||
        definition.manifest.empty() || url.find_first_of("?#") != std::string::npos ||
        url.find('\0') != std::string::npos ||
        definition.worker.find('\0') != std::string_view::npos ||
        definition.manifest.find('\0') != std::string_view::npos)
      invalid("invalid background worker");
    if (!url.empty() && url.back() != '/')
      url.push_back('/');
    url.append(definition.worker);
  }
  void start(module definition) override {
    const std::string manifest{definition.manifest};
    caors_bg_open(this, url.c_str(), manifest.c_str(), timeout);
    stopped = false;
  }
  ~web_driver() override { close(); }
  service_status status() const noexcept override {
    const int state = caors_bg_state(this);
    if (state < 0)
      return service_status::unavailable;
    return state ? service_status::ready : service_status::starting;
  }
  bool valid(const operation& op) const noexcept override {
    return (op.mode == output_mode::preallocated || op.mode == output_mode::owned) && !op.compute &&
           !op.compute_owned;
  }
  std::uint64_t max_sequence() const noexcept override { return UINT32_MAX; }
  bool account(std::size_t& working, std::size_t input,
               std::size_t output) const noexcept override {
    // 独立传输区与宿主接收区同时计入预算。
    const auto remaining = std::numeric_limits<std::size_t>::max() - working;
    if (input > INT32_MAX || output > INT32_MAX || input > remaining || output > remaining - input)
      return false;
    working += input + output;
    return true;
  }
  void dispatch(work& r) noexcept override {
    caors_bg_send(this, static_cast<unsigned>(r.id.sequence), r.op, r.input.data(), r.input.size(),
                  r.out.data_.size());
  }
  bool poll(work& r) noexcept override {
    unsigned info[2]{};
    const int status = caors_bg_take(this, r.cancelled ? nullptr : r.out.data_.data(), info);
    if (status < 0)
      r.error = compute_error{compute_errc::worker_lost};
    else if (status == 1)
      r.out.data_.resize_uninitialized(info[0]);
    else if (status == 2)
      r.error =
          compute_error{compute_errc::operation_failed, caors::submit_error::invalid, info[1]};
    else if (status == 3)
      r.error = compute_error{compute_errc::invalid_output};
    return status != 0;
  }
  void close() noexcept override {
    if (!stopped)
      caors_bg_stop(this);
    stopped = true;
  }
};

std::unique_ptr<driver> make_driver(const web_backend& config, module definition, memory_budget&) {
  return std::make_unique<web_driver>(config, definition);
}
#else
std::unique_ptr<driver> make_driver(const web_backend&, module, memory_budget&) {
  invalid("Web Worker requires Emscripten");
}
#endif
} // namespace caors::background::detail
