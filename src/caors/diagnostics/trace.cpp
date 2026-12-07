// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/diagnostics/trace.h"

#include "caors/base/config.h"
#include "sink_scope.h"

namespace caors::diagnostics {

void trace_sink::record(std::string_view name, std::chrono::steady_clock::time_point begin,
                        std::chrono::steady_clock::time_point end) noexcept {
  using scope = detail::sink_scope<trace_sink>;
  if (scope::contains(*this)) {
    detail::count_drop(reentrant_);
    return;
  }
  scope active{*this};
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    write({name, begin, end, std::this_thread::get_id()});
#if CAORS_HAS_EXCEPTIONS
  } catch (...) {
    detail::count_drop(failures_);
  }
#endif
}

} // namespace caors::diagnostics
