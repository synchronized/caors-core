// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/as_result.h"
#include "caors/async/completion.h"
#include "caors/async/timer.h"
#include "caors/async/when.h"

namespace {
[[maybe_unused]] caors::task<void>
no_exceptions_probe(caors::execution::executor_ref target,
                    caors::shared_operation<void> completion, caors::scope& group) {
  if (co_await caors::schedule_on{target})
    co_await completion;
  co_await group.join();
  (void)co_await caors::as_result(caors::when_all());
  co_await caors::with_timeout(caors::sleep_for(std::chrono::milliseconds{1}),
                                      std::chrono::seconds{1});
}
} // namespace
