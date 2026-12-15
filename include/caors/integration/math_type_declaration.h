// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/type_declaration.h"
#include "caors/math.h"

#include <string_view>

namespace caors {

// 数学别名与对应的原生类型共用声明。各翻译单元须在首次查询前包含本头。
template <> struct type_declaration_traits<math::vec2> {
  static constexpr type_declaration value{
      stable_type_id::literal("f74bb9be-b226-4357-b1d3-2daeef8ea58a"), "caors.math.vec2"};
};
template <> struct type_declaration_traits<math::vec3> {
  static constexpr type_declaration value{
      stable_type_id::literal("aeade0ca-3df1-4b81-b8d6-85a1f0d92a56"), "caors.math.vec3"};
};
template <> struct type_declaration_traits<math::vec4> {
  static constexpr type_declaration value{
      stable_type_id::literal("142728e5-6c99-4c85-ae77-3250338aeb58"), "caors.math.vec4"};
};
template <> struct type_declaration_traits<math::quat> {
  static constexpr type_declaration value{
      stable_type_id::literal("4c7a7131-724f-4e57-bc0c-eccd4f260474"), "caors.math.quat"};
};
template <> struct type_declaration_traits<transform> {
  static constexpr type_declaration value{
      stable_type_id::literal("86864fe6-e765-4888-8616-fde6b951368c"), "caors.math.transform"};
};
template <> struct type_declaration_traits<math::mat2> {
  static constexpr type_declaration value{
      stable_type_id::literal("a36de460-58f2-400e-b202-936c639a6b87"), "caors.math.mat2"};
};
template <> struct type_declaration_traits<math::mat3> {
  static constexpr type_declaration value{
      stable_type_id::literal("fe1834de-ed67-4ca6-adca-d4406fcccaba"), "caors.math.mat3"};
};
template <> struct type_declaration_traits<math::mat4> {
  static constexpr type_declaration value{
      stable_type_id::literal("222dfa86-5e51-437c-be00-cb8560ac6d2a"), "caors.math.mat4"};
};
template <> struct type_declaration_traits<math::rect> {
  static constexpr type_declaration value{
      stable_type_id::literal("ebefb1ca-d090-4f92-9d01-69e706a54d45"), "caors.math.rect"};
};
template <> struct type_declaration_traits<math::aabb> {
  static constexpr type_declaration value{
      stable_type_id::literal("fe37b805-3532-472d-a744-67b90de2b3ce"), "caors.math.aabb"};
};
template <> struct type_declaration_traits<math::triangle> {
  static constexpr type_declaration value{
      stable_type_id::literal("f1a2fb68-642f-4389-93f8-996720881c5c"), "caors.math.triangle"};
};
template <> struct type_declaration_traits<math::ray> {
  static constexpr type_declaration value{
      stable_type_id::literal("f72ffc3f-f8a3-4ec2-a850-e9e45c383128"), "caors.math.ray"};
};
template <> struct type_declaration_traits<math::sphere> {
  static constexpr type_declaration value{
      stable_type_id::literal("a577200b-10c5-4a71-8fe5-a3bebd21723b"), "caors.math.sphere"};
};
template <> struct type_declaration_traits<math::plane> {
  static constexpr type_declaration value{
      stable_type_id::literal("93bda6af-cae8-4e35-abe1-0144e715f4b6"), "caors.math.plane"};
};
template <> struct type_declaration_traits<math::frustum> {
  static constexpr type_declaration value{
      stable_type_id::literal("5b8a516d-88c3-4e70-b74d-99b656158ab0"), "caors.math.frustum"};
};
template <> struct type_declaration_traits<math::dvec2> {
  static constexpr type_declaration value{
      stable_type_id::literal("b702dc53-3837-43d3-b558-e53cc47eae00"), "caors.math.dvec2"};
};
template <> struct type_declaration_traits<math::dvec3> {
  static constexpr type_declaration value{
      stable_type_id::literal("78f223da-704c-475a-8851-11f683943713"), "caors.math.dvec3"};
};
template <> struct type_declaration_traits<math::dvec4> {
  static constexpr type_declaration value{
      stable_type_id::literal("059a925a-c167-4f74-a2db-c5715fbc4d07"), "caors.math.dvec4"};
};
template <> struct type_declaration_traits<math::dquat> {
  static constexpr type_declaration value{
      stable_type_id::literal("ef4466ba-1d64-4b68-8721-218e7fcc1051"), "caors.math.dquat"};
};
template <> struct type_declaration_traits<math::dmat2> {
  static constexpr type_declaration value{
      stable_type_id::literal("b3d06f71-57af-48c0-8d8b-39d3e42f1ccd"), "caors.math.dmat2"};
};
template <> struct type_declaration_traits<math::dmat3> {
  static constexpr type_declaration value{
      stable_type_id::literal("e3e73ac6-3ff4-447e-a8db-e3a466ae9de6"), "caors.math.dmat3"};
};
template <> struct type_declaration_traits<math::dmat4> {
  static constexpr type_declaration value{
      stable_type_id::literal("33062780-fe15-42ad-ba74-245ff6021666"), "caors.math.dmat4"};
};
template <> struct type_declaration_traits<math::drect> {
  static constexpr type_declaration value{
      stable_type_id::literal("027c891e-417b-4110-9586-023993ba9f01"), "caors.math.drect"};
};
template <> struct type_declaration_traits<math::daabb> {
  static constexpr type_declaration value{
      stable_type_id::literal("177850c0-8133-4fc5-9aef-7964d320f3af"), "caors.math.daabb"};
};
template <> struct type_declaration_traits<math::dtriangle> {
  static constexpr type_declaration value{
      stable_type_id::literal("1354610d-74db-4308-8811-f391d826d754"), "caors.math.dtriangle"};
};
template <> struct type_declaration_traits<math::dray> {
  static constexpr type_declaration value{
      stable_type_id::literal("a1e1040c-73ee-47a2-a362-417a738b7b6f"), "caors.math.dray"};
};
template <> struct type_declaration_traits<math::dsphere> {
  static constexpr type_declaration value{
      stable_type_id::literal("3e372e59-7035-4973-8428-f620da684286"), "caors.math.dsphere"};
};
template <> struct type_declaration_traits<math::dplane> {
  static constexpr type_declaration value{
      stable_type_id::literal("14aaf8b7-31bc-4553-b5c7-b4f54418d0df"), "caors.math.dplane"};
};
template <> struct type_declaration_traits<math::dfrustum> {
  static constexpr type_declaration value{
      stable_type_id::literal("f9d7807a-6990-4a5a-b345-a2bbedb06a75"), "caors.math.dfrustum"};
};
template <> struct type_declaration_traits<math::ivec2> {
  static constexpr type_declaration value{
      stable_type_id::literal("5a4bd465-35b6-4840-9414-cffa49d11b27"), "caors.math.ivec2"};
};
template <> struct type_declaration_traits<math::ivec3> {
  static constexpr type_declaration value{
      stable_type_id::literal("37f5537b-b50a-4ba0-931b-bd6530a19af3"), "caors.math.ivec3"};
};
template <> struct type_declaration_traits<math::ivec4> {
  static constexpr type_declaration value{
      stable_type_id::literal("afd73663-79f0-46e8-9a41-717efc4f9867"), "caors.math.ivec4"};
};
template <> struct type_declaration_traits<math::irect> {
  static constexpr type_declaration value{
      stable_type_id::literal("006b9cc3-1f74-409b-8b60-92c4f695bf98"), "caors.math.irect"};
};
template <> struct type_declaration_traits<math::iaabb> {
  static constexpr type_declaration value{
      stable_type_id::literal("4278d421-4e08-4f53-b5d5-6a0fe33eae69"), "caors.math.iaabb"};
};
template <> struct type_declaration_traits<math::uvec2> {
  static constexpr type_declaration value{
      stable_type_id::literal("ec060ab8-1472-4193-9c08-af18e627479f"), "caors.math.uvec2"};
};
template <> struct type_declaration_traits<math::uvec3> {
  static constexpr type_declaration value{
      stable_type_id::literal("16396d19-efd7-473b-9da0-5689342d0b80"), "caors.math.uvec3"};
};
template <> struct type_declaration_traits<math::uvec4> {
  static constexpr type_declaration value{
      stable_type_id::literal("8068ee0e-396e-46bf-9d71-2d35346cc114"), "caors.math.uvec4"};
};

} // namespace caors
