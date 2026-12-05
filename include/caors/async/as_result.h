// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/async/task.h"

namespace caors::async {
/** @brief 将子任务的异常（包括取消和超时）保存为 exception_ptr，业务返回值原样保留。 */
template <class T> task<result<T, std::exception_ptr>> as_result(task<T> input) {
  using output = result<T, std::exception_ptr>;
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    if constexpr (std::is_void_v<T>) {
      co_await std::move(input);
      co_return output{};
    } else {
      co_return output{std::in_place, co_await std::move(input)};
    }
#if CAORS_HAS_EXCEPTIONS
  } catch (...) {
    co_return output{unexpected{std::current_exception()}};
  }
#endif
}
} // namespace caors::async
