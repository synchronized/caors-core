// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/value/value.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <limits>
#include <memory_resource>

TEST_CASE("冻结与切片共享长期字节块，自身追加允许扩容", "[core]") {
  caors::core::byte_buffer bytes;
  std::array input{std::byte{1}, std::byte{2}, std::byte{3}};
  bytes.append(input);
  bytes.append(bytes.view().first(2));
  CHECK(bytes[3] == input[0]);
  const auto* address = bytes.data();
  auto frozen = std::move(bytes).freeze();
  REQUIRE(frozen);
  CHECK(bytes.empty());
  CHECK(frozen->view().data() == address);
  auto slice = frozen->slice(1, 2);
  REQUIRE(slice);
  CHECK(slice->view().data() == address + 1);
  CHECK_FALSE(frozen->slice(2, (std::numeric_limits<std::size_t>::max)()));
  caors::core::value binary{*slice};
  CHECK(binary.get_if<caors::core::shared_byte_buffer>()->view()[1] == input[2]);
}

TEST_CASE("暂存资源的字节通过显式复制发布", "[core]") {
  caors::core::shared_byte_buffer published;
  {
    std::pmr::monotonic_buffer_resource scratch;
    caors::core::byte_buffer bytes{scratch};
    bytes.resize(4);
    CHECK(bytes[2] == std::byte{});
    bytes[2] = std::byte{9};
    CHECK_FALSE(std::move(bytes).freeze());
    REQUIRE(bytes.size() == 4);
    published = caors::core::shared_byte_buffer::copy(bytes.view());
  }
  CHECK(published.view()[2] == std::byte{9});
}
