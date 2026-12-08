// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/construction.h"

namespace caors::meta::detail {

/** @brief 注册表持有的构造记录。参数描述借用原生模块的静态签名，注解随记录销毁。 */
struct construction_data {
  template <typename T>
  static construction_data make_resource_factory(caors::memory::memory_resource& record_resource,
                                                 construction::resource_factory_fn create,
                                                 construction::resource_destroy_fn destroy);

  using invoker = result<any> (*)(meta::type, std::span<any>, caors::memory::memory_resource*);
  construction_data(type_id owner, std::span<const parameter_descriptor> parameters, invoker call,
                    construction_source source, caors::memory::memory_resource& resource)
      : owner_(owner), parameters_(parameters), invoke_(call), source_(source),
        metadata_(resource) {}

  template <typename T, typename... Parameters, typename Call>
  static construction_data describe(caors::memory::memory_resource& resource, Call call,
                                    construction_source source = construction_source::constructor);

  template <typename T, typename... Parameters>
  static construction_data make(caors::memory::memory_resource& record_resource);

  template <typename T, typename... Parameters>
  static construction_data make_constructor(caors::memory::memory_resource& record_resource);

  template <typename T, auto Factory, typename R, typename... Parameters>
  static construction_data make_factory(caors::memory::memory_resource& record_resource,
                                        R (*)(Parameters...));

  type_id owner_;
  std::span<const parameter_descriptor> parameters_;
  invoker invoke_;
  result<any> (*invoke_borrowed_)(type, std::span<const argument>,
                                  caors::memory::memory_resource*){};
  bool (*matches_)(std::span<const argument>){};
  construction::resource_factory_fn resource_factory_{};
  construction::resource_destroy_fn destroy_{};
  construction_source source_;
  std::size_t index_{};
  metadata_set metadata_;
};
} // namespace caors::meta::detail
