// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/type_declaration.h"
#include "caors/math.h"

#include <string_view>

namespace caors::integration::detail {

struct math_identity {
  guid id;
  std::string_view name;
};

template <typename T> struct math_description;

template <> struct math_description<math::vec2> {
  static constexpr math_identity identity{guid::literal("f74bb9be-b226-4357-b1d3-2daeef8ea58a"),
                                          "caors.math.vec2"};
};
template <> struct math_description<math::vec3> {
  static constexpr math_identity identity{guid::literal("aeade0ca-3df1-4b81-b8d6-85a1f0d92a56"),
                                          "caors.math.vec3"};
};
template <> struct math_description<math::vec4> {
  static constexpr math_identity identity{guid::literal("142728e5-6c99-4c85-ae77-3250338aeb58"),
                                          "caors.math.vec4"};
};
template <> struct math_description<math::quat> {
  static constexpr math_identity identity{guid::literal("4c7a7131-724f-4e57-bc0c-eccd4f260474"),
                                          "caors.math.quat"};
};
template <> struct math_description<transform> {
  static constexpr math_identity identity{guid::literal("86864fe6-e765-4888-8616-fde6b951368c"),
                                          "caors.math.transform"};
};
template <> struct math_description<math::mat2> {
  static constexpr math_identity identity{guid::literal("a36de460-58f2-400e-b202-936c639a6b87"),
                                          "caors.math.mat2"};
};
template <> struct math_description<math::mat3> {
  static constexpr math_identity identity{guid::literal("fe1834de-ed67-4ca6-adca-d4406fcccaba"),
                                          "caors.math.mat3"};
};
template <> struct math_description<math::mat4> {
  static constexpr math_identity identity{guid::literal("222dfa86-5e51-437c-be00-cb8560ac6d2a"),
                                          "caors.math.mat4"};
};
template <> struct math_description<math::rect> {
  static constexpr math_identity identity{guid::literal("ebefb1ca-d090-4f92-9d01-69e706a54d45"),
                                          "caors.math.rect"};
};
template <> struct math_description<math::aabb> {
  static constexpr math_identity identity{guid::literal("fe37b805-3532-472d-a744-67b90de2b3ce"),
                                          "caors.math.aabb"};
};
template <> struct math_description<math::triangle> {
  static constexpr math_identity identity{guid::literal("f1a2fb68-642f-4389-93f8-996720881c5c"),
                                          "caors.math.triangle"};
};
template <> struct math_description<math::ray> {
  static constexpr math_identity identity{guid::literal("f72ffc3f-f8a3-4ec2-a850-e9e45c383128"),
                                          "caors.math.ray"};
};
template <> struct math_description<math::sphere> {
  static constexpr math_identity identity{guid::literal("a577200b-10c5-4a71-8fe5-a3bebd21723b"),
                                          "caors.math.sphere"};
};
template <> struct math_description<math::plane> {
  static constexpr math_identity identity{guid::literal("93bda6af-cae8-4e35-abe1-0144e715f4b6"),
                                          "caors.math.plane"};
};
template <> struct math_description<math::frustum> {
  static constexpr math_identity identity{guid::literal("5b8a516d-88c3-4e70-b74d-99b656158ab0"),
                                          "caors.math.frustum"};
};
template <> struct math_description<math::dvec2> {
  static constexpr math_identity identity{guid::literal("b702dc53-3837-43d3-b558-e53cc47eae00"),
                                          "caors.math.dvec2"};
};
template <> struct math_description<math::dvec3> {
  static constexpr math_identity identity{guid::literal("78f223da-704c-475a-8851-11f683943713"),
                                          "caors.math.dvec3"};
};
template <> struct math_description<math::dvec4> {
  static constexpr math_identity identity{guid::literal("059a925a-c167-4f74-a2db-c5715fbc4d07"),
                                          "caors.math.dvec4"};
};
template <> struct math_description<math::dquat> {
  static constexpr math_identity identity{guid::literal("ef4466ba-1d64-4b68-8721-218e7fcc1051"),
                                          "caors.math.dquat"};
};
template <> struct math_description<math::dmat2> {
  static constexpr math_identity identity{guid::literal("b3d06f71-57af-48c0-8d8b-39d3e42f1ccd"),
                                          "caors.math.dmat2"};
};
template <> struct math_description<math::dmat3> {
  static constexpr math_identity identity{guid::literal("e3e73ac6-3ff4-447e-a8db-e3a466ae9de6"),
                                          "caors.math.dmat3"};
};
template <> struct math_description<math::dmat4> {
  static constexpr math_identity identity{guid::literal("33062780-fe15-42ad-ba74-245ff6021666"),
                                          "caors.math.dmat4"};
};
template <> struct math_description<math::drect> {
  static constexpr math_identity identity{guid::literal("027c891e-417b-4110-9586-023993ba9f01"),
                                          "caors.math.drect"};
};
template <> struct math_description<math::daabb> {
  static constexpr math_identity identity{guid::literal("177850c0-8133-4fc5-9aef-7964d320f3af"),
                                          "caors.math.daabb"};
};
template <> struct math_description<math::dtriangle> {
  static constexpr math_identity identity{guid::literal("1354610d-74db-4308-8811-f391d826d754"),
                                          "caors.math.dtriangle"};
};
template <> struct math_description<math::dray> {
  static constexpr math_identity identity{guid::literal("a1e1040c-73ee-47a2-a362-417a738b7b6f"),
                                          "caors.math.dray"};
};
template <> struct math_description<math::dsphere> {
  static constexpr math_identity identity{guid::literal("3e372e59-7035-4973-8428-f620da684286"),
                                          "caors.math.dsphere"};
};
template <> struct math_description<math::dplane> {
  static constexpr math_identity identity{guid::literal("14aaf8b7-31bc-4553-b5c7-b4f54418d0df"),
                                          "caors.math.dplane"};
};
template <> struct math_description<math::dfrustum> {
  static constexpr math_identity identity{guid::literal("f9d7807a-6990-4a5a-b345-a2bbedb06a75"),
                                          "caors.math.dfrustum"};
};
template <> struct math_description<math::ivec2> {
  static constexpr math_identity identity{guid::literal("5a4bd465-35b6-4840-9414-cffa49d11b27"),
                                          "caors.math.ivec2"};
};
template <> struct math_description<math::ivec3> {
  static constexpr math_identity identity{guid::literal("37f5537b-b50a-4ba0-931b-bd6530a19af3"),
                                          "caors.math.ivec3"};
};
template <> struct math_description<math::ivec4> {
  static constexpr math_identity identity{guid::literal("afd73663-79f0-46e8-9a41-717efc4f9867"),
                                          "caors.math.ivec4"};
};
template <> struct math_description<math::irect> {
  static constexpr math_identity identity{guid::literal("006b9cc3-1f74-409b-8b60-92c4f695bf98"),
                                          "caors.math.irect"};
};
template <> struct math_description<math::iaabb> {
  static constexpr math_identity identity{guid::literal("4278d421-4e08-4f53-b5d5-6a0fe33eae69"),
                                          "caors.math.iaabb"};
};
template <> struct math_description<math::uvec2> {
  static constexpr math_identity identity{guid::literal("ec060ab8-1472-4193-9c08-af18e627479f"),
                                          "caors.math.uvec2"};
};
template <> struct math_description<math::uvec3> {
  static constexpr math_identity identity{guid::literal("16396d19-efd7-473b-9da0-5689342d0b80"),
                                          "caors.math.uvec3"};
};
template <> struct math_description<math::uvec4> {
  static constexpr math_identity identity{guid::literal("8068ee0e-396e-46bf-9d71-2d35346cc114"),
                                          "caors.math.uvec4"};
};

template <typename T>
concept described_math_type = requires { math_description<T>::identity; };

} // namespace caors::integration::detail

namespace caors::identity {

/** @brief 读取 CAORS 数学类型的稳定名称。各模块须在首次实例化前包含本头。 */
template <integration::detail::described_math_type T> struct type_name_traits<T> {
  static constexpr auto value = integration::detail::math_description<T>::identity.name;
};

/** @brief 读取 CAORS 数学类型的固定 GUID。原生类型别名共享同一声明。 */
template <integration::detail::described_math_type T> struct type_guid_traits<T> {
  static constexpr auto value = integration::detail::math_description<T>::identity.id;
};

} // namespace caors::identity
