---
document_id: caors.foundation.consolidated.caors-math-design
version: "0.12"
design_status: accepted_target
implementation_status: repository_verified
source_commit: ee680d5e4bd2468e67cc7f8834d066513f3e0032
updated: 2026-12-05
source_documents: 1
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->
# Caors Math Design — 统一设计 v0.12

> 文档职责：附件 v0.12 的目标契约。当前公共接口见 [Math 参考](../../reference/math.md)，仓内验证范围见 [Math 验收记录](../../records/2026-12-05-foundation-math.md)。
> 活动任务与实施状态以[开发计划](../foundation-redesign.md)为唯一入口，版本范围见[v0.9.0](../../versions/v0.9.0.md)。
> 保留的历史阶段、候选签名和“已确认”描述仅表示来源设计状态；实际验收另写 Record。


> **文档身份**：这是设计归并稿，不是已验证 API Reference；专题 accepted 只表示目标契约已讨论，未视为代码已实现。原文中的候选签名、未决问题及验收状态仍保留。
> **合并规则**：依据源文档的当前修订和覆盖条款；专门的 Review/“现行补充”优先于同一来源中的历史候选；未能在源码中验证的事项明确标识为待核对。
> **范围**：GLM、数学约定、Transform、Geometry、布局及迁移。

## 阅读导航

1. [Math / GLM / Geometry](#专题-01math--glm--geometry) — `caors-math-v0.01.md`

## 文档优先级与语义

本归并稿按主题保留原始具体契约，避免丢失独立章节和测试编号。遇到原文的“覆盖”“现行补充”或“本轮新增”时按较新的明确修订解释；任何同级冲突记录为待确认，不能默默选择或为适配代码自行变更。仓库当前实现以源码与 Reference 为准；重构目标以本文件所合并契约为准。


---

## 专题 01：Math / GLM / Geometry

*来源：`caors-math-v0.01.md`，保留原始决策编号与验收条件。*

## Math 架构设计 v0.01

M01–M09 已确认目标方向；API 为设计示例，尚未审查源码或编译。Math 仅依赖 Base 与 GLM；上层 adapters 负责 Meta/Serialization 集成。

### M01 GLM 与公共类型
保留 GLM 别名，不包装基础运算。根命名空间 caors 提供 vec2/3/4、ivec2/3/4、uvec2/3/4、dvec2/3/4、mat2/3/4、quat；扩展算法位于 caors::math。固定 GLM 版本，通过 caors::caors Target 统一配置，禁止模块私自改变影响 ABI/ODR 的宏。默认 packed、float、弧度，不全局强制 SIMD/aligned，不依赖默认构造初始化。直接使用 glm::dot/normalize/cross 等。

### M02–M04 坐标、矩阵、精度
右手系，+X right、+Y up、-Z forward，米、秒、弧度；提供六方向常量。Importer 转换源资产坐标。Column-major、列向量、m[column][row]；Local=T*R*S，World=Parent*Local，Clip=P*V*M*p；NDC depth [0,1]。Math 提供标准投影，Render 决定 Reverse-Z，后端 Y 方向适配由 Render/Granit 接口审查后确定，禁止重复翻转。默认 float，显式 double；不提供全局 real_t 切换，大世界另议。

### M05 Transform
```cpp
struct transform {
  vec3 translation{0.0f};
  quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
  vec3 scale{1.0f};
};
namespace math {
mat4 to_matrix(const transform&);
vec3 transform_point(const mat4&, const vec3&);
vec3 transform_vector(const mat4&, const vec3&);
std::optional<vec3> try_transform_normal(const mat4&, const vec3&);
std::optional<transform> try_decompose_trs(const mat4&, float tolerance = 1e-5f);
std::optional<mat4> try_inverse_affine(const mat4&);
}
```
纯值 TRS，无动态分配、缓存、Hierarchy 或身份。World Local 使用 TRS，派生 World 使用 mat4，非均匀缩放与旋转可产生 Shear；不提供假定 TRS 闭合的乘法。Point w=1、Vector w=0，Normal 用线性逆转置；仿射 point 不做透视除法。分解支持非均匀/负缩放，确定性符号分配，重组误差满足容差；拒绝零缩放、超容差 Shear、Perspective、非有限值。keep_world 失败不改变层级。Quaternion 表示旋转须归一化且非零，SLERP/NLERP，Euler 仅输入/展示，持久顺序 x,y,z,w（GLM 构造参数顺序不同）。容差尺度与奇异性判定待测试冻结。

### M06 Geometry
```cpp
struct aabb { vec3 min, max; };
struct sphere { vec3 center; float radius; };
struct ray { vec3 origin, direction; };
struct plane { vec3 normal; float distance; };
struct triangle { vec3 a,b,c; };
struct frustum { std::array<plane,6> planes; };
enum class containment { outside, intersecting, inside };
```
AABB min<=max，允许零体积与显式 Empty；Sphere radius>=0；Ray 非零方向，不强制归一化，仿射变换保持 t，只有单位方向时 t 为距离。Plane 单位法线，dot(n,p)+d=0；Frustum 内向法线；Triangle 允许退化，算法显式处理。非成员 contains/intersects/merge/transform_aabb/intersect(ray,aabb/triangle)->optional<ray_hit>/classify(frustum,aabb)。默认初始化、Empty 编码、ray_hit 字段及无限远投影的退化平面处理待实现确定。首版不实现 OBB/Convex Hull/GJK/EPA/BVH/Octree/KD-Tree；空间索引由领域需求驱动。

### M07 布局与 SIMD
Packed CPU 预期 vec2=8、vec3=12、vec4=16、quat=16、mat3=36、mat4=64、transform=40 字节；编译期验证，不视为已验证 ABI。GPU 由 Render 定义明确布局、offset/stride/alignment 并核对 shader，不能直接假设 GLM memcpy 兼容。CPU/GPU/SIMD 布局分离；首版 GLM/自动向量化，热点再做批量 Transform/AABB/Culling/Pose 与 SoA/AoSoA，不建立通用 SIMD 层。

### M08 Meta / Serialization
上层集成同时依赖 Math 与 Meta，不新增强制 Target。GLM 别名同一 native type/type GUID，不重复注册。数学类型使用具名 Record（vec x/y/z/w、quat x/y/z/w、transform translation/rotation/scale、aabb min/max、sphere center/radius；mat4 固定列顺序）。稳定类型 GUID 与字段名称，不依赖内存偏移、GLM 名称或版本；遵循 Core Value 的 Record 类型 GUID + 字符串字段键契约。具名字段支持 Path/Patch/Diff/Override；Cooked 顶点和矩阵数组使用领域二进制格式。Editor Euler 展示不改变 Quaternion 权威数据。旧 Core 数学 Representation/Sequence 示例不作为本次数学类型默认持久策略；具体注册策略需与 Meta/Serialization 实现验证，不引入数学专用 Value Kind。

### M09 目录及实施
include/caors/math/{config,types,constants,transform,quaternion,matrix,projection}.h；geometry/{aabb,sphere,ray,plane,triangle,frustum,intersection}.h；detail/；src 对应，不强制 header-only。
P0 固定 GLM 及布局测试；P1 类型/坐标；P2 TRS/投影；P3 Geometry；P4 Meta 集成；P5 World/Render 测试；P6 性能驱动 SIMD。测试非均匀/负缩放、奇异矩阵、Quaternion 插值、TRS 往返、Frustum、几何边界及跨后端投影。未验证现有源码、GLM 版本、Granit 接口或编译。

### CMATH01–14 迁移补充
CAORS v0.8.0 matrix.h 使用 row-major 存储但列向量语义；transform.h 已采用 T*R*S。迁移逐元素 new[col][row]=old(row,col)，不转置数学矩阵，不 memcpy。projection.h 已支持 RH/LH 与两种深度，默认 RH/ZO，后端 Y 翻转及 Reverse-Z 归 Gneiss Render。GLM Alias 不重复包装 dot/cross 等；原自研 vector/matrix/quaternion 替换，geometry/transform/projection 重构，保留有效测试。registration.h 改显式 Registry；serialization.h 的旧数组 codec 改具名 Record，旧格式仅在确有数据需求时显式迁移，禁止猜测矩阵布局。原生共享 Key 对 GLM 实际类型唯一，别名不重复注册；旧 Type GUID 仅在验证语义及迁移后复用。数学类型持久化不含 property_id 或字段 GUID。GLM 版本、布局、旧格式兼容、分解容差、跨 DLL 测试未验证。

---

## 来源与实施说明

- `caors-math-v0.01.md`：Math / GLM / Geometry

新文件不修改既有代码或历史文档。合并后的具体 API 仍以编译原型、源码审计与测试验证结果为准。
