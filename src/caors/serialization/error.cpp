// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"

namespace caors::serialization {
namespace {

class serialization_category final : public std::error_category {
public:
  const char* name() const noexcept override { return "caors.serialization"; }
  std::string message(int value) const override {
    switch (static_cast<errc>(value)) {
    case errc::success:
      return "success";
    case errc::invalid_argument:
      return "invalid argument";
    case errc::invalid_type:
      return "invalid type";
    case errc::invalid_field:
      return "invalid field";
    case errc::missing_type:
      return "missing type";
    case errc::not_found:
      return "not found";
    case errc::already_exists:
      return "already exists";
    case errc::duplicate_name:
      return "duplicate name";
    case errc::duplicate_field:
      return "duplicate field";
    case errc::recursion_limit:
      return "recursion limit";
    case errc::schema_mismatch:
      return "schema fingerprint mismatch";
    case errc::unsupported:
      return "unsupported";
    }
    return "unknown serialization error";
  }
};

} // namespace

const std::error_category& error_category() noexcept {
  static const serialization_category category;
  return category;
}

std::error_code make_error_code(errc code) noexcept {
  return {static_cast<int>(code), error_category()};
}

} // namespace caors::serialization
