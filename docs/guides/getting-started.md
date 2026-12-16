<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 在 C++20 工程中使用 CAORS

先按[构建与安装](build.md)生成安装前缀。将下面两个文件放在一个独立目录里。
这个例子只链接 `base`，用运行时查询检查头文件和已加载的运行库是否报告相同版本。

## CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.23)
project(hello_caors LANGUAGES CXX)
find_package(caors CONFIG REQUIRED COMPONENTS base)
add_executable(hello main.cpp)
target_compile_features(hello PRIVATE cxx_std_20)
target_link_libraries(hello PRIVATE caors::base)
```

## main.cpp

```cpp
#include <caors/version.h>
#include <iostream>

int main() {
  const auto version = caors::get_version_string();
  std::cout << version << '\n';
  return version == caors::k_version_string ? 0 : 1;
}
```

## 构建与运行

在已初始化工具链的终端里，将 `/path/to/prefix` 替换为安装前缀。下面用 Ninja 和 Release 配置。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/path/to/prefix
cmake --build build
./build/hello
```

Windows 上运行 `.\build\hello.exe`。使用共享库时要先按[部署说明](build.md)配置动态库搜索路径。
程序应输出版本号并以零退出。版本一致只验证这一项，跨模块交换 C++ 对象还要满足[模块边界](../concepts/module-boundary.md)。

管理源码依赖见[父工程和离线缓存](third-party-dependencies.md)。要保存自定义对象，可从[可编译的存档示例](../../tests/installed_package/components/serialization_native.cpp)开始。
