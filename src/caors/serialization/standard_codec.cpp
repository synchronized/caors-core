// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/cap/codec/std.h"

#include "caors/config.h"
#include "detail/utf8.h"

namespace caors::serialization::cap::detail {
namespace {
using path_codec = standard_codec<std::filesystem::path>;
} // namespace

error path_codec::write(logical::writer& out, const std::filesystem::path& value) {
  std::u8string text;
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    text = value.generic_u8string();
#if CAORS_HAS_EXCEPTIONS
  } catch (const std::filesystem::filesystem_error&) {
    return errc::invalid_argument;
  }
#endif
  std::string_view bytes{reinterpret_cast<const char*>(text.data()), text.size()};
  if (!serialization::detail::is_valid_utf8(bytes))
    return errc::invalid_argument;
  return out.write_string(bytes);
}

result<std::filesystem::path> path_codec::construct(logical::reader_node in) {
  auto text = in.string();
  if (!text || !serialization::detail::is_valid_utf8(*text))
    return unexpected{error{errc::invalid_argument}};
  return std::filesystem::path{std::u8string{text->begin(), text->end()}};
}

error path_codec::restore_into(logical::reader_node in, std::filesystem::path& target) {
  auto value = construct(in);
  if (!value)
    return value.error();
  target = std::move(*value);
  return {};
}
} // namespace caors::serialization::cap::detail
