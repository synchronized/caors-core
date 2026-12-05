<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Foundation Math 仓内验收

2026-12-05，在 `feature/foundation-redesign` 完成 CAORS Math 的仓内实现与本机验收。依据为 [Math 目标契约](../plans/foundation/math.md)，公共行为见 [Math 参考](../reference/math.md)。

| 验收项 | 本机结果 |
| --- | --- |
| 构建与公开头 | Windows x64、MSVC 19.41、Debug 共享库，公开头逐个编译。`caors.headers`、`caors.math.basic`、`caors.math.meta`、`caors.serialization.math` 四组 CTest 均通过。 |
| 数学约定和几何 | 覆盖 GLM 紧凑布局、六方向、四元数最短弧、TRS、负缩放、剪切、有限与无限远投影、视锥剔除、空盒和双面射线求交。Windows 下再用 clang-cl 23.1.6 从本机安装前缀编译运行全部基础数学用例，38 个用例、621 条断言通过。 |
| 注册和持久化 | 在可执行文件中解析共享库登记的 GLM 原生类型。二阶矩阵和三角形的单双精度记录均完成 JSON 和 MessagePack 往返。覆盖 `translation.x` 后生成单条嵌套补丁，应用并恢复原生变换成功。 |
| 场景用法 | 相机、渲染管线、序列化三个示例运行成功。渲染示例从局部盒计算世界包围盒，两件物体可见，左侧远处物体被剔除。 |
| 包与基准源码 | 安装到仓内私有前缀后，独立 CMake 工程通过 `find_package(caors)` 编译并运行 `caors.installed_consumer`。MSVC Release 编译通过现有 Math 基准翻译单元。本次未采集性能基线。 |

## 设计取舍与验收范围

视锥保留六个具名平面，现有反射字段和存档依赖这些名字。几何类型归入 `math/geometry/`，`math/aabb.h` 和 `math/registration.h` 保留原有包含路径。`rect` 继续服务于视口与配置记录。

本次验证覆盖 CPU 数学以及 CAORS 仓内对 World/Render 用法的模拟。宿主实际渲染、GPU 缓冲与着色器布局在对应后端接入时验证；Linux、Web 发布矩阵在版本合并验收时运行。这些项目不阻塞本次仓内功能验收。专用 SIMD 仍以真实热点和同机基线为启动条件。
