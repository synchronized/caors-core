// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/error.h"

namespace caors {
namespace {

class caors_error_category final : public std::error_category {
public:
  [[nodiscard]] const char* name() const noexcept override { return "caors"; }

  [[nodiscard]] std::string message(int condition) const override {
    switch (static_cast<errc>(condition)) {
    case errc::success:
      return "success";
    case errc::invalid_argument:
      return "invalid argument";
    case errc::frozen:
      return "frozen";
    case errc::pending:
      return "pending";
    case errc::cancelled:
      return "cancelled";
    case errc::unsupported:
      return "unsupported";
    case errc::out_of_memory:
      return "out of memory";
    case errc::backend_failure:
      return "backend failure";
    }

    return "unknown caors error";
  }
};

} // namespace

const std::error_category& error_category() noexcept {
  static const caors_error_category category;
  return category;
}

std::error_code make_error_code(errc code) noexcept {
  return std::error_code{static_cast<int>(code), error_category()};
}

} // namespace caors
