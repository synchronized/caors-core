<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Math

`caors::math` 是 CAORS 的基础数学值类型模块。它面向游戏、编辑器、资源导入和运行期动态调用等常见场景，
提供稳定、轻量、无额外所有权语义的值类型。

数学值类型使用 C++ 标准库与 GLM。反射注册、序列化等运行期能力由上层按需包含对应适配头。

## 只读取数学类型的名称与 GUID

游戏可单独请求并链接 `caors::math_identity`，包含 `caors/integration/math_type_declaration.h`。例如，`caors::declared_type_name<math::vec3>()` 返回 `caors.math.vec3`，`caors::declared_stable_type_id<math::vec3>()` 可在编译期读取已有的持久类型身份。相同原生类型的别名（包括 `glm::vec3`）共享身份，单精度和双精度类型各有自己的 GUID。

使用这些类型做身份查询或原生反射的翻译单元、宿主和插件，要在首次实例化前包含同一声明头。数学反射及数学存档适配已包含它；宿主和插件交换原生对象仍应遵守类型键绑定约定。[独立消费用例](../../tests/installed_package/math_identity_component/game.cpp)

## 头文件

链接 `caors::caors` 后可通过 `<caors/math/config.h>` 使用固定版本的 GLM。该头检查紧凑 CPU 布局、右手坐标和零到一的裁剪深度。库和调用方须共用这些约定。根命名空间的矩阵别名直接使用 GLM 的紧凑方阵。[依赖与构建](../guides/third-party-dependencies.md)

```cpp
#include <caors/math.h>
```

也可以按需包含细分头文件：

```cpp
#include <caors/math/vector.h>
#include <caors/math/types.h>
#include <caors/math/constants.h>
#include <caors/math/functions.h>
#include <caors/math/quaternion.h>
#include <caors/math/matrix.h>
#include <caors/math/transform.h>
#include <caors/math/projection.h>
#include <caors/math/rect.h>
#include <caors/math/geometry/aabb.h>
#include <caors/math/geometry.h>
```

`types.h` 汇集基础类型别名。几何类型可分别包含 `geometry/` 下的 `aabb.h`、`sphere.h`、`plane.h`、`frustum.h`、`ray.h`、`triangle.h`。反射注册和序列化记录使用独立适配头：

```cpp
#include <caors/integration/math_meta.h>
#include <caors/integration/math_serialization.h>
```

## 当前类型和模板别名

`caors::vec2/3/4` 以及对应的 `dvec`、`ivec`、`uvec` 直接使用 GLM 的紧凑向量类型。
`caors::vec3`、`caors::math::vec3` 和 `glm::vec3` 可传给同一函数、查询同一反射类型。
使用 `caors::vec3{0}` 或 `caors::vec3{1}` 显式填充分量。普通向量运算采用 GLM 的规则，混合精度表达式先将操作数显式转换为目标向量和标量类型。

基础类型使用模板实现，并提供常用别名：

- `vec2_t<T>` / `vec3_t<T>` / `vec4_t<T>`
- `quat_t<T>`
- `mat2_t<T>` / `mat3_t<T>` / `mat4_t<T>`
- `rect_t<T>`
- `aabb_t<T>`
- `ray_t<T>` / `sphere_t<T>` / `plane_t<T>` / `frustum_t<T>`
- `triangle_t<T>` / `ray_hit_t<T>`，单精度别名为 `triangle` / `ray_hit`，双精度为 `dtriangle` / `dray_hit`

默认短名仍表示单精度版本：

- `caors::math::vec2` / `vec3` / `vec4`，等价于 `vec2f` / `vec3f` / `vec4f`
- `caors::math::quat`，等价于 `quatf`
- `caors::mat2`、`caors::mat3`、`caors::mat4`，在 `caors::math` 下也可使用
- `caors::math::rect`，等价于 `rectf`
- `caors::math::aabb`，等价于 `aabbf`

当前还提供这些常用标量别名：

- 双精度：`dvec2`、`dvec3`、`dvec4`、`dquat`、`dmat2`、`dmat3`、`dmat4`、`drect`、`daabb`、
  `dray`、`dsphere`、`dplane`
- 32 位整型：`ivec2`、`ivec3`、`ivec4`、`irect`、`iaabb`
- 32 位无符号整型向量：`uvec2`、`uvec3`、`uvec4`

`irect` 适合 UI 布局、像素区域、贴图 atlas、窗口/裁剪矩形和网格单元区域。它的 `center()` 走整数除法，
需要亚像素或精确中心时应使用 `rect` / `drect`。

几何辅助类型默认短名也是单精度：

- `caors::math::ray`
- `caors::math::sphere`
- `caors::math::plane`
- `caors::math::frustum`

它们分别等价于 `rayf`、`spheref`、`planef`、`frustumf`。需要双精度时使用 `dray`、`dsphere`、`dplane`、
`dfrustum`。

## 使用示例

世界空间使用右手系，长度用米，时间用秒，角度用弧度。`math::direction` 提供六个单精度单位向量：`right/left` 对应 ±X，`up/down` 对应 ±Y，`forward` 指向 −Z，`backward` 指向 +Z。

```cpp
caors::math::vec3 position{1.0F, 2.0F, 3.0F};
caors::math::vec3 velocity{0.0F, 1.0F, 0.0F};

position += velocity * 0.016F;

float distance = caors::math::length(position);
caors::math::vec3 direction = caors::math::normalized(position);
```

判断旋转等价用 `math::rotation_equivalent(a, b, tolerance)`。它先归一化，再比较单位四元数之和与之差中较短的弦长，默认容差为 1e-5。零四元数、非有限输入或负容差返回 false。`nearly_equal` 仍逐分量比较，能区分 q 与 −q。

对于来自输入设备、资产或工具的浮点向量和四元数，可用 `math::try_normalize(value)`。成功返回单位方向或单位旋转；零输入、NaN 或无穷返回空。若游戏需要把微小输入视为零，调用方按自己的单位设置阈值。

矩阵使用列主序，`m[col][row]` 访问指定元素。旧行主序数组逐元素按 `m[col][row] = old[row * N + col]` 迁移。用 `mat4{0}` 构造零矩阵，`mat4{1}` 构造单位矩阵。

```cpp
caors::mat4 transform{1};
caors::math::vec4 point = transform * caors::math::vec4{1.0F, 2.0F, 3.0F, 1.0F};
```

四元数 `caors::quat` 和 `caors::dquat` 分别是 GLM 的单精度和双精度类型。`w` 是标量部分，
四标量构造顺序为 `(w, x, y, z)`。显式使用 `caors::quat{1, 0, 0, 0}` 表示单位旋转。
反射和序列化仍按 `x`、`y`、`z`、`w` 的字段名绑定。使用 `glm::angleAxis` 时传入弧度和单位轴，
若原轴长度未知，先检查非零并归一化。

对两个单位四元数插值时，`math::slerp(a, b, t)` 使用 GLM 的最短弧球面插值，均匀改变角度。`math::nlerp(a, b, t)` 将端点对齐到同一半球，线性混合后归一化。两者的插值参数均取 `[0, 1]`，端点 `q` 与 `-q` 表示同一姿态。

```cpp
caors::quat rotation = glm::angleAxis(radians, caors::vec3{0.0F, 0.0F, 1.0F});
caors::math::vec3 rotated = caors::math::rotate(rotation, caors::math::vec3{1.0F, 0.0F, 0.0F});
```

## 包围盒

`aabb{}` 表示原点上的一个点。累积一组对象的边界时用 `aabb::empty()` 作为初值。任一轴上 `min > max` 表示空盒，相等的边界仍包含该坐标。空盒沿用现有的 `min`、`max` 记录字段，工厂函数分别将三个分量设为 1 和 0。

空盒与任何盒或视锥均无交集。按集合包含关系，任何盒都包含空盒。`merge(empty, box)` 返回该盒，`expanded(empty, point)` 得到仅含该点的盒。空盒的 `size()` 和 `center()` 返回零向量，判空使用 `is_empty()`。

用 `math::transform_aabb(world_matrix, local_bounds)` 从局部盒计算世界轴对齐包围盒。传入有限仿射矩阵，可含旋转、镜像、剪切或零缩放。压成平面或点的结果仍是有效包围盒，空盒经过变换仍为空。

外部数据可使用 `math::try_transform_aabb`。矩阵最后一行必须恰为 (0, 0, 0, 1)。非有限矩阵、非有限端点和计算结果溢出均返回空 optional。有效空盒返回包含空盒的 optional。

`math::classify(frustum, box)` 返回 `math::containment`。空盒或完全处在任一裁剪面外侧的盒为 `outside`。六个半空间都包含整个盒时为 `inside`，包括从内侧贴面的盒。其余候选盒为 `intersecting`，包括从外侧刚好接触裁剪面的盒。六面测试用于保守剔除，棱角附近可能保留实际分离的候选盒。`math::intersects(frustum, box)` 对后两类返回真。

## 射线求交

包含 `<caors/math/geometry/intersection.h>` 或聚合头 `<caors/math.h>` 后，可调用 `math::intersect(ray, box)` 和 `math::intersect(ray, triangle)`。两者返回可选的 `ray_hit_t<T>`，其中 `T` 是输入标量的公共类型。命中记录仅保存最早的非负参数 `t`。命中点为 `ray.origin + t * ray.direction`，单位方向下的 `t` 才等于距离。将射线移到另一仿射坐标系时，把起点按点变换、方向按向量变换，即可沿用这个参数。

包围盒包含边界，起点在盒内或表面时返回 `t = 0`。三角形接受两面、边和顶点，平行、共面、退化或投影面积落入舍入误差范围时返回空。两种查询都要求有限坐标和非零方向，未命中或命中参数超出结果类型的表示范围时返回空。

## 变换和投影

`math::try_from_euler_xyz(vec3{rx, ry, rz})` 接受右手系弧度，按固定外部轴依次执行 X、Y、Z 旋转。
对列向量，相应四元数为 `qz * qy * qx`。也可传入 dvec3。任意分量非有限时返回空。
例如绕 X 和 Y 各转正 90°，正 Y 先转到正 Z，再转到正 X。
这里只提供角度到姿态的正向转换，包含中间角为 ±π/2 的情况。反解可能多值，编辑器需自行保留显示角度。

用 `caors::transform` 保存局部平移、旋转和缩放。默认值是单位变换。矩阵通过 `matrix * vector` 作用于列向量，先缩放，再旋转，最后平移。

```cpp
caors::transform local{position, rotation, scale};
caors::mat4 transform = caors::math::to_matrix(local);
```

这等价于：

```cpp
caors::math::translation(position) *
    caors::math::rotation(rotation) *
    caors::math::scaling(scale);
```

点、向量和方向使用不同 helper，避免把平移错误地应用到方向上：

```cpp
caors::math::vec3 world_point = caors::math::transform_point(transform, local_point);
caors::math::vec3 world_vector = caors::math::transform_vector(transform, local_vector);
caors::math::vec3 world_direction = caors::math::transform_direction(transform, local_direction);
```

表面法线用 `math::try_transform_normal(matrix, normal)`。它对法线应用线性部分的逆转置并返回单位向量，在非均匀缩放和剪切后仍与变换后的切线垂直。零法线或含非有限分量的法线返回空。

`math::try_inverse_affine(matrix)` 返回仿射逆矩阵。两个接口都要求矩阵有限且末行为 `(0, 0, 0, 1)`。当线性部分的行列式绝对值不超过三列长度之积乘以单精度机器 epsilon 时，两者均返回空。逆矩阵超出单精度范围时求逆返回空，法线仍可独立计算。投影矩阵求逆沿用 `math::try_inverse()`。

`math::try_decompose_trs(matrix, tolerance)` 从有限仿射矩阵恢复局部变换。缩放符号可以与旋转互相抵消，所以分解结果采用固定约定：保持方向时三个缩放均为正，发生镜像时只在 X 轴保留负号。需要比较变换时，用 `to_matrix()` 重组后比较。

容差默认 `1e-5F`，须有限且非负。它同时约束单位基轴间的点积绝对值，以及重组后每列相对于原列长度的误差。零缩放、退化基轴、透视和超出容差的剪切均返回空。例如，父节点的非均匀缩放叠加子节点旋转后可能产生剪切，此时世界变换应保留为矩阵。

正交相机参数来自编辑器时，可用 `math::try_orthographic(left, right, bottom, top, near_z, far_z)`。交换一对边界可翻转对应轴，适用于 Y 向下的视口或反向深度。任一对边界重合、输入非有限或矩阵系数超出浮点范围时返回空。

反向深度的视锥用 `math::extract_reverse_z_frustum(vp)` 提取，近面和远面按几何距离命名。无限远时远面法线为零，保留侧面和近面的裁剪。常规 `extract_frustum` 的近远面依旧按裁剪深度的下界与上界排列。

需要反向深度时，显式调用 `math::try_reverse_z_perspective(fov_y, aspect, near_z, far_z)`。
它使用零到一的深度范围，近面映射到 1，远面映射到 0，支持正无穷远面。默认右手系，左手系传入模板参数
`math::handedness::left`。参数无效或投影系数无法表示时返回空。调用方负责匹配深度清屏值和比较方式。

编辑器可用 `math::try_perspective(fov_y, aspect, near_z, far_z)` 校验透视相机。垂直视场角须在 0 到 π 弧度之间（开区间），宽高比和近面距离须为有限正数，远面距离须大于近面。输入无效或矩阵系数无法表示时返回空，成功时可直接使用返回的矩阵渲染。

透视投影的 `far_z` 可传 `std::numeric_limits<float>::infinity()`（双精度用 `double`），`near_z` 仍须为有限正数。`perspective()` 和 `perspective_view_projection()` 均支持这种用法。深度随距离趋近 1；提取出的远平面法线为零，点、球和包围盒继续按近面及四个侧面裁剪。

省略投影模板参数时使用右手系和 `[0, 1]` 深度。也可显式选择手系和裁剪深度：

```cpp
using caors::math::clip_depth;
using caors::math::handedness;

caors::math::mat4 projection =
    caors::math::perspective<handedness::right, clip_depth::zero_to_one>(
        caors::math::radians(60.0F), aspect, near_z, far_z);
```

同时提供便捷函数，适合普通调用和文档示例：

```cpp
caors::math::mat4 view =
    caors::math::look_at_rh(eye, target, up);

caors::math::mat4 perspective =
    caors::math::perspective_rh_zo(caors::math::radians(60.0F), aspect, near_z, far_z);

caors::math::mat4 ortho =
    caors::math::orthographic_rh_zo(left, right, bottom, top, near_z, far_z);
```

命名规则：

- `rh` / `lh` 表示右手系 / 左手系。
- `zo` 表示裁剪空间深度范围 `[0, 1]`，常用于 Vulkan / D3D 风格后端。
- `no` 表示裁剪空间深度范围 `[-1, 1]`，常用于 OpenGL 风格后端。

`caors::math` 只表达通用数学约定，不直接依赖 Vulkan、D3D 或 OpenGL。后续 `caors-vulkan`
可以在自己的模块内把这些矩阵和 `VkViewport`、`VkRect2D`、Y 翻转或后端特定 clip 修正规则对接起来。

视锥体和屏幕坐标 helper 只处理通用矩阵数学，不隐式翻转 Y 轴或绑定某个渲染后端：

```cpp
caors::math::mat4 vp =
    caors::math::perspective_view_projection<handedness::right, clip_depth::zero_to_one>(
        eye, target, up, caors::math::radians(60.0F), aspect, near_z, far_z);

caors::math::frustum frustum =
    caors::math::extract_frustum<clip_depth::zero_to_one>(vp);

caors::math::vec3 screen =
    caors::math::project_point<clip_depth::zero_to_one>(vp, viewport, world);
```

HUD 或编辑器可以用 `try_project_point(vp, viewport, world, screen)` 处理可能落在相机平面上的点。当齐次 `w` 太接近零、视口或深度跨度退化、坐标或结果非有限时，函数返回 `false` 并把 `screen` 清零。成功表示可以进行透视除法，屏幕外和相机背后的点也可能成功；是否绘制由调用方按可见性决定。负视口高度与反向深度区间均可使用。

如果反投影在热点循环中使用，推荐先对 view-projection 求逆并复用结果：

```cpp
caors::math::mat4 inverse_vp{0};
if (caors::math::try_inverse(vp, inverse_vp)) {
  caors::math::vec3 world{};
  caors::math::try_unproject_point<clip_depth::zero_to_one>(inverse_vp, viewport, screen, world);
}
```

`examples/math/render_pipeline.cpp` 展示了更完整的组合方式：构造 camera view-projection，提取
frustum，裁剪一组 AABB，再把可见对象中心点投影到屏幕并反投影回世界坐标。

## Meta 注册和序列化

### 冻结计划的具名记录

游戏在 CMake 中请求 `COMPONENTS math_serialization`，链接 `caors::math_serialization`。在创建游戏配置的注册代时，包含 `caors/integration/math_serialization.h` 并调用
`integration::register_math_records(builder)`。登记使用调用模块的原生类型编号。宿主和插件需要按具体数学类型交换对象时，在各自首次使用前绑定同一类型键。它登记单精度局部变换、十四组单双精度数学类型，以及八种 32 位整数类型（`ivec2/3/4`、`uvec2/3/4`、`irect`、`iaabb`）。每个不同的原生类型都有固定 GUID 和局部版本 1。同一形状的不同精度使用相同字段名，按各自的标量类型读写。
相机示例把这些记录与业务类型一起冻结，用同一计划写出并恢复配置。[相机配置示例](../../examples/math/serialization.cpp)

向量、四元数使用 `x/y/z/w` 中对应的具名分量。矩形、包围盒、射线、球体、平面和视锥使用各自的具名字段。
`triangle` 以 `a`、`b`、`c` 三个具名顶点持久化。`mat2/3/4` 的 `columns` 字段按维度保存定长列序列，每列都是具名向量。
例如 `projection.columns[3].x` 对应原生矩阵的 `projection[3][0]`。JSON 和 MessagePack 使用相同的字段和列序。

### 反射属性注册

编辑器在 CMake 中请求组件 `math_meta`，链接 `caors::math_meta`。在宿主构建注册表时调用一次：

```cpp
caors::meta::registry_builder builder;
if (auto status = caors::integration::register_math_types(builder); status.failed())
  return status;
// 业务类型也在此阶段登记，最后统一 build()。
auto registry = builder.build();
```

批量入口登记单精度数学类型和 `transform`。需要额外类型时，在冻结前调用
`integration::register_math_type<math::dvec3>(builder)` 等单类型入口。两种入口都采用内建名称与稳定 GUID。
重复登记或遇到冲突时检查返回值，创建新构建器后重试。调用方持有冻结代期间，可读取和写入原生对象的反射属性。

游戏通过反射恢复存档中的原生对象时，每代只调用一次上面的 `integration::register_math_records(builder)`。
它一次提供相同的字段描述和版本 1 存档元数据，编辑器也可在这一代修改对象。
仅将 JSON 或 MessagePack 解析为逻辑值时无需登记数学类型。只做数学计算时链接 `caors::math` 即可。

## 当前边界

- 当前没有 SIMD 后端。
- 向量和矩阵的维度、标量与存储布局沿用 GLM，GPU 缓冲的对齐和步长由渲染模块定义。
- 当前没有完整相机对象、骨骼或完整碰撞系统；frustum 只提供基础平面提取和粗略裁剪 helper。
- 当前 benchmark 已覆盖 math 纯计算和 `meta::property` / `meta::method` /
  `any` / `any_ref` 动态路径；是否把 `vec2`、`vec3`、`vec4`、`quat` 加入 fast path 后续以这些数据为依据。

这些能力会根据实际使用和 benchmark 数据逐步加入。

## Traits 和第三方适配

`caors/math/traits.h` 提供 CAORS 数学类型的轻量 traits：

- `vector_traits<T>`：向量标量类型、分量数量和按下标访问。
- `matrix_traits<T>`：矩阵标量类型、行列数量和按行列访问。
- `quaternion_traits<T>`、`rect_traits<T>`、`aabb_traits<T>`、`ray_traits<T>`、
  `sphere_traits<T>`、`plane_traits<T>`、`frustum_traits<T>`：对应类型的命名成员访问。

当前 traits 描述 GLM 和 CAORS 数学值类型的结构。GLM 的编译配置及矩阵下标约定见[头文件](#头文件)。
