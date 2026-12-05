// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <utility>

namespace caors::execution::detail {

template <class T> class scoped_binding final {
public:
  scoped_binding(const T*& slot, const T& value) noexcept
      : slot_(slot), previous_(std::exchange(slot, &value)) {}
  scoped_binding(const scoped_binding&) = delete;
  scoped_binding& operator=(const scoped_binding&) = delete;
  ~scoped_binding() { slot_ = previous_; }

private:
  const T*& slot_;
  const T* previous_;
};

} // namespace caors::execution::detail
