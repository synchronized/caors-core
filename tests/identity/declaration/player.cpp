// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/type_declaration.h"

namespace game {
struct player {};
}

template <> struct caors::type_declaration_traits<game::player> {
  static constexpr caors::type_declaration value{
      .stable_id = caors::stable_type_id::literal("2148d12b-9da2-4582-967a-5703297b465c"),
      .name = "game.player"};
};

static_assert(caors::declared_type_name<const game::player&>() == "game.player");
constexpr auto player = caors::declared_type<const game::player&>();
static_assert(player.name == "game.player");
static_assert(player.stable_id == caors::declared_stable_type_id<game::player>());
static_assert(caors::declared_type<game::player*>().name.empty());

using caors::declared_stable_type_id;
using caors::stable_type_id;

constexpr auto player_id = declared_stable_type_id<game::player>();
static_assert(player_id == declared_stable_type_id<const volatile game::player&>());
static_assert(player_id == declared_stable_type_id<game::player&&>());
static_assert(declared_stable_type_id<game::player*>() == stable_type_id::nil());
template <typename T>
concept complete = requires { sizeof(T); };
static_assert(!complete<caors::allocator<char>>);
static_assert(!complete<caors::string_name>);

static_assert(caors::declared_type_name<std::string>() == "std.string");
static_assert(declared_stable_type_id<const std::string&>() ==
              stable_type_id::literal("3a700a36-50fc-46c6-882a-e770250defd6"));
static_assert(caors::declared_type_name<caors::string>() == "caors.string");
static_assert(declared_stable_type_id<const caors::string&>() ==
              stable_type_id::literal("e53cec32-8025-4dc2-bb1f-8aa09826ad5a"));
static_assert(caors::declared_type_name<std::string_view>() == "std.string_view");
static_assert(declared_stable_type_id<const std::string_view&>() ==
              stable_type_id::literal("32eb257a-83b3-4638-b352-74be780beea6"));
static_assert(caors::declared_type_name<std::filesystem::path>() == "std.filesystem.path");
static_assert(declared_stable_type_id<const std::filesystem::path&>() ==
              stable_type_id::literal("a0d04c14-666e-4070-bc92-953cac4ba9c6"));
static_assert(caors::declared_type_name<std::chrono::nanoseconds>() == "std.chrono.nanoseconds");
static_assert(declared_stable_type_id<const std::chrono::nanoseconds&>() ==
              stable_type_id::literal("7fa23043-e9be-426c-b4db-7e084f3c0365"));
static_assert(caors::declared_type_name<std::chrono::microseconds>() == "std.chrono.microseconds");
static_assert(declared_stable_type_id<const std::chrono::microseconds&>() ==
              stable_type_id::literal("892576b4-2387-4454-b594-b1a153deb8ee"));
static_assert(caors::declared_type_name<std::chrono::milliseconds>() == "std.chrono.milliseconds");
static_assert(declared_stable_type_id<const std::chrono::milliseconds&>() ==
              stable_type_id::literal("fc270697-1d71-41e8-b6ad-f0a20ec07834"));
static_assert(caors::declared_type_name<std::chrono::seconds>() == "std.chrono.seconds");
static_assert(declared_stable_type_id<const std::chrono::seconds&>() ==
              stable_type_id::literal("71400b94-a3a7-490f-87b8-a276686b107a"));
static_assert(caors::declared_type_name<std::chrono::minutes>() == "std.chrono.minutes");
static_assert(declared_stable_type_id<const std::chrono::minutes&>() ==
              stable_type_id::literal("ebb3c3cd-da34-4a3c-81c5-0f0122c0cc45"));
static_assert(caors::declared_type_name<std::chrono::hours>() == "std.chrono.hours");
static_assert(declared_stable_type_id<const std::chrono::hours&>() ==
              stable_type_id::literal("ea2857ff-a9d4-425a-845d-64d3df9d45c7"));
static_assert(caors::declared_type_name<std::chrono::system_clock::time_point>() ==
              "std.chrono.system_clock.time_point");
static_assert(declared_stable_type_id<const std::chrono::system_clock::time_point&>() ==
              stable_type_id::literal("afd6dd8b-4782-4f74-9ba0-61c589e5d7f0"));
static_assert(caors::declared_type_name<caors::guid>() == "caors.guid");
static_assert(declared_stable_type_id<const caors::guid&>() ==
              stable_type_id::literal("09c2f449-8fdb-4385-9e86-802df809c683"));
static_assert(caors::declared_type_name<caors::stable_type_id>() == "caors.stable_type_id");
static_assert(declared_stable_type_id<const caors::stable_type_id&>() ==
              stable_type_id::literal("7f3176b6-8f96-441c-84da-2164dcf75125"));
static_assert(caors::declared_type_name<caors::string_name>() == "caors.string_name");
static_assert(declared_stable_type_id<const caors::string_name&>() ==
              stable_type_id::literal("cbe9d06f-7922-4890-ae7d-a2a535376565"));

// 独立样本固定公开名称及持久身份，避免实现表意外漂移。
static_assert(caors::declared_type_name<bool>() == "bool");
static_assert(declared_stable_type_id<const bool&>() ==
              stable_type_id::literal("15792a12-3790-4f06-8a13-eeba9368bd7f"));
static_assert(caors::declared_type_name<std::int8_t>() == "i8");
static_assert(declared_stable_type_id<const std::int8_t&>() ==
              stable_type_id::literal("2d64f3d4-eb81-4e16-878b-e9865ef2a884"));
static_assert(caors::declared_type_name<std::uint8_t>() == "u8");
static_assert(declared_stable_type_id<const std::uint8_t&>() ==
              stable_type_id::literal("8a38543f-d295-43b3-a7bc-a8ac12c95f0b"));
static_assert(caors::declared_type_name<std::int16_t>() == "i16");
static_assert(declared_stable_type_id<const std::int16_t&>() ==
              stable_type_id::literal("169a1782-7ac0-483a-88de-584995f2cab3"));
static_assert(caors::declared_type_name<std::uint16_t>() == "u16");
static_assert(declared_stable_type_id<const std::uint16_t&>() ==
              stable_type_id::literal("057d9136-4790-4e50-be54-bcca60bd8415"));
static_assert(caors::declared_type_name<std::int32_t>() == "i32");
static_assert(declared_stable_type_id<const std::int32_t&>() ==
              stable_type_id::literal("705f4179-7f85-481c-96f4-af6cdc5bc9db"));
static_assert(caors::declared_type_name<std::uint32_t>() == "u32");
static_assert(declared_stable_type_id<const std::uint32_t&>() ==
              stable_type_id::literal("8b38e160-f171-4b93-88a5-1e40ad1af0db"));
static_assert(caors::declared_type_name<std::int64_t>() == "i64");
static_assert(declared_stable_type_id<const std::int64_t&>() ==
              stable_type_id::literal("6f47282e-802d-42cf-b6c2-e77946c26cf0"));
static_assert(caors::declared_type_name<std::uint64_t>() == "u64");
static_assert(declared_stable_type_id<const std::uint64_t&>() ==
              stable_type_id::literal("8a25cbd8-466b-4840-81fa-99dbbde33e6b"));
static_assert(caors::declared_type_name<float>() == "f32");
static_assert(declared_stable_type_id<const float&>() ==
              stable_type_id::literal("a15a5fa2-80d9-4686-a171-b991a736c80a"));
static_assert(caors::declared_type_name<double>() == "f64");
static_assert(declared_stable_type_id<const double&>() ==
              stable_type_id::literal("cfccc004-4262-41e0-8342-0d23238a0d7e"));
template <typename T> constexpr bool check_native_integer(std::string_view fallback) {
  if constexpr (std::is_same_v<T, std::int32_t> || std::is_same_v<T, std::uint32_t> ||
                std::is_same_v<T, std::int64_t> || std::is_same_v<T, std::uint64_t>)
    return declared_stable_type_id<T>() != stable_type_id{};
  return caors::declared_type_name<T>() == fallback && !declared_stable_type_id<T>();
}

static_assert(check_native_integer<long>("long"));
static_assert(check_native_integer<unsigned long>("unsigned_long"));
static_assert(check_native_integer<long long>("long_long"));
static_assert(check_native_integer<unsigned long long>("unsigned_long_long"));
static_assert(!declared_stable_type_id<char>());
static_assert(!declared_stable_type_id<long double>());
static_assert(!declared_stable_type_id<int*>());
static_assert(stable_type_id::parse("2148d12b-9da2-4582-967a-5703297b465c") == player_id);
static_assert(!stable_type_id::parse("invalid"));
static_assert(stable_type_id::parse("00000000-0000-0000-0000-000000000000") == stable_type_id{});
static_assert(sizeof(stable_type_id) == sizeof(caors::guid));
static_assert(std::is_trivially_copyable_v<stable_type_id>);
static_assert(!std::is_convertible_v<caors::guid, stable_type_id>);
static_assert(!std::is_convertible_v<stable_type_id, caors::guid>);

int main() {}
