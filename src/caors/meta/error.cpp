// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/error.h"

namespace caors::meta {
namespace {

class registration_category final : public std::error_category {
public:
  const char* name() const noexcept override { return "caors.meta.registration"; }
  std::string message(int value) const override {
    switch (static_cast<registration_errc>(value)) {
    case registration_errc::success:
      return "success";
    case registration_errc::invalid_argument:
      return "invalid argument";
    case registration_errc::invalid_type:
      return "invalid type";
    case registration_errc::invalid_field:
      return "invalid field";
    case registration_errc::missing_type:
      return "missing type";
    case registration_errc::not_found:
      return "not found";
    case registration_errc::already_exists:
      return "already exists";
    case registration_errc::duplicate_id:
      return "duplicate id";
    case registration_errc::duplicate_name:
      return "duplicate name";
    case registration_errc::duplicate_guid:
      return "duplicate guid";
    case registration_errc::duplicate_component:
      return "duplicate component";
    case registration_errc::duplicate_field:
      return "duplicate field";
    case registration_errc::duplicate_method:
      return "duplicate method";
    case registration_errc::inconsistent_type:
      return "inconsistent type";
    case registration_errc::inconsistent_type_model:
      return "inconsistent type model";
    case registration_errc::missing_parent:
      return "missing parent";
    case registration_errc::frozen:
      return "frozen";
    case registration_errc::unsupported:
      return "unsupported";
    }
    return "unknown meta error";
  }
};

} // namespace

const std::error_category& error_category() noexcept {
  static const registration_category category;
  return category;
}

std::error_code make_error_code(registration_errc code) noexcept {
  return {static_cast<int>(code), error_category()};
}

} // namespace caors::meta
