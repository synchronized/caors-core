// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/runtime/type_id.h"
#include "caors/memory/resource/default_resource.h"
#include "caors/memory/unique_ptr.h"

#include <type_traits>
#include <utility>

namespace caors::meta::cap::detail {

/** @brief 已登记的静态能力键和借用的数据指针。 */
struct capability_entry {
  type_id key{};
  const void* data = nullptr;

  [[nodiscard]] bool valid() const noexcept { return key && data != nullptr; }
};

/** @brief 注册类型拥有的 capability 数据基类。内部用于保存 concept table 或动态数据。 */
class owned_capability_base {
public:
  virtual ~owned_capability_base() = default;

  [[nodiscard]] virtual const void* data() const noexcept = 0;
};

/** @brief 保存一份具体 capability 数据，并向类型数据暴露稳定只读指针。 */
template <typename Capability> class owned_capability final : public owned_capability_base {
public:
  using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;

  explicit owned_capability(capability_type capability) : capability_(std::move(capability)) {}

  [[nodiscard]] const void* data() const noexcept override { return &capability_; }
  [[nodiscard]] capability_type& value() noexcept { return capability_; }

private:
  capability_type capability_;
};

/** @brief 用 CAORS 内存资源构造一份可按基类保存的 owned capability 数据。 */
template <typename Capability>
[[nodiscard]] auto make_owned_capability(Capability capability,
                                         memory::memory_resource* resource = nullptr) {
  using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
  using storage_type = owned_capability<capability_type>;

  memory::memory_resource* resolved = resource != nullptr ? resource : &memory::default_resource();
  auto* storage = memory::make<storage_type>(resolved, capability_type{std::move(capability)});
  std::unique_ptr<storage_type, memory::erased_deleter<owned_capability_base>> result{storage};
  result.get_deleter().reset(resolved, [](void* user_data, void* value) noexcept {
    memory::destroy(static_cast<storage_type*>(value),
                    static_cast<memory::memory_resource*>(user_data));
  });
  return result;
}

/** @brief 注册类型上的一条动态 capability 记录，可保存 ops/concept table 或每类型动态数据。 */
struct capability_data {
  type_id key{};
  const void* data = nullptr;
  memory::unique_ptr<owned_capability_base> owned{};

  [[nodiscard]] bool valid() const noexcept { return key && data != nullptr; }
};

} // namespace caors::meta::cap::detail
