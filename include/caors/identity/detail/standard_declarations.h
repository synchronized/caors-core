// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/string_fwd.h"
#include "caors/identity/detail/declaration_traits.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>

namespace caors {

class string_name;

template <> struct type_declaration_traits<std::string> {
  static constexpr type_declaration value{
      stable_type_id::literal("3a700a36-50fc-46c6-882a-e770250defd6"), "std.string"};
};

template <> struct type_declaration_traits<caors::string> {
  static constexpr type_declaration value{
      stable_type_id::literal("e53cec32-8025-4dc2-bb1f-8aa09826ad5a"), "caors.string"};
};

template <> struct type_declaration_traits<std::string_view> {
  static constexpr type_declaration value{
      stable_type_id::literal("32eb257a-83b3-4638-b352-74be780beea6"), "std.string_view"};
};

template <> struct type_declaration_traits<std::filesystem::path> {
  static constexpr type_declaration value{
      stable_type_id::literal("a0d04c14-666e-4070-bc92-953cac4ba9c6"), "std.filesystem.path"};
};

template <> struct type_declaration_traits<std::chrono::nanoseconds> {
  static constexpr type_declaration value{
      stable_type_id::literal("7fa23043-e9be-426c-b4db-7e084f3c0365"), "std.chrono.nanoseconds"};
};

template <> struct type_declaration_traits<std::chrono::microseconds> {
  static constexpr type_declaration value{
      stable_type_id::literal("892576b4-2387-4454-b594-b1a153deb8ee"), "std.chrono.microseconds"};
};

template <> struct type_declaration_traits<std::chrono::milliseconds> {
  static constexpr type_declaration value{
      stable_type_id::literal("fc270697-1d71-41e8-b6ad-f0a20ec07834"), "std.chrono.milliseconds"};
};

template <> struct type_declaration_traits<std::chrono::seconds> {
  static constexpr type_declaration value{
      stable_type_id::literal("71400b94-a3a7-490f-87b8-a276686b107a"), "std.chrono.seconds"};
};

template <> struct type_declaration_traits<std::chrono::minutes> {
  static constexpr type_declaration value{
      stable_type_id::literal("ebb3c3cd-da34-4a3c-81c5-0f0122c0cc45"), "std.chrono.minutes"};
};

template <> struct type_declaration_traits<std::chrono::hours> {
  static constexpr type_declaration value{
      stable_type_id::literal("ea2857ff-a9d4-425a-845d-64d3df9d45c7"), "std.chrono.hours"};
};

template <> struct type_declaration_traits<std::chrono::system_clock::time_point> {
  static constexpr type_declaration value{
      stable_type_id::literal("afd6dd8b-4782-4f74-9ba0-61c589e5d7f0"),
      "std.chrono.system_clock.time_point"};
};

template <> struct type_declaration_traits<caors::guid> {
  static constexpr type_declaration value{
      stable_type_id::literal("09c2f449-8fdb-4385-9e86-802df809c683"), "caors.guid"};
};

template <> struct type_declaration_traits<caors::stable_type_id> {
  static constexpr type_declaration value{
      stable_type_id::literal("7f3176b6-8f96-441c-84da-2164dcf75125"), "caors.stable_type_id"};
};

template <> struct type_declaration_traits<caors::string_name> {
  static constexpr type_declaration value{
      stable_type_id::literal("cbe9d06f-7922-4890-ae7d-a2a535376565"), "caors.string_name"};
};

} // namespace caors
