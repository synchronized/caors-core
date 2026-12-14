<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors Math Architecture — v0.264
状态：CMA01–48 已确认；实现及验收待完成。

| ID | 契约 |
|---|---|
| CMA01 | 保留 GLM 作为 Caors Math 基础 |
| CMA02 | 不重复实现通用 Vector / Matrix |
| CMA03 | 保留 Packed Math Value |
| CMA04 | 统一 GLM 有效配置及构建约束 |
| CMA05 | 类型大小检查不是完整 ABI 保证 |
| CMA06 | 引擎默认右手坐标系 |
| CMA07 | 引擎默认 Y Up |
| CMA08 | 相机局部 Forward 为 −Z |
| CMA09 | 数学角度默认弧度 |
| CMA10 | Gneiss 世界长度默认米 |
| CMA11 | Column Vector 语义 |
| CMA12 | Parent × Local 层级组合 |
| CMA13 | 保留 caors::transform 作为 TRS Value |
| CMA14 | Caors Transform 不包含领域状态 |
| CMA15 | Local 与 World Transform 分离 |
| CMA16 | World 支持完整 Affine |
| CMA17 | 不强制 World Matrix 分解为 TRS |
| CMA18 | 首版允许 Mat4 保存 World Transform |
| CMA19 | Compact Affine 按需求研究 |
| CMA20 | 保留受检 TRS Decomposition |
| CMA21 | 不可表达 TRS 转换明确失败 |
| CMA22 | 不静默丢弃剪切 |
| CMA23 | Reparent Keep World 失败保证 |
| CMA24 | Quaternion 分量相等与旋转等价分离 |
| CMA25 | Euler Angle 明确旋转顺序 |
| CMA26 | Euler Display State 不进入基础 Transform |
| CMA27 | 默认 Clip Depth Zero-to-one |
| CMA28 | World Space 与 Backend Viewport 分离 |
| CMA29 | Backend Y 方向适配由 Granit 管理 |
| CMA30 | Reverse-Z 明确 Depth Mapping |
| CMA31 | Reverse-Z 协调 Pipeline、Frustum、Reconstruction |
| CMA32 | 保留保守 Frustum Culling |
| CMA33 | Bounds 数学优先复用 Caors |
| CMA34 | Visibility 和 Spatial Index 由 Granit 管理 |
| CMA35 | CPU Math Layout 不等于 GPU Layout |
| CMA36 | GPU Packing 由 Granit 管理 |
| CMA37 | 直接 GPU Copy 需要布局验证 |
| CMA38 | Jolt 类型显式转换 |
| CMA39 | Rigid Pose 与 Affine 分离 |
| CMA40 | Shape Scale 与 Body Pose 分离 |
| CMA41 | Physics 不静默接受不可表达 Transform |
| CMA42 | 持久化使用明确逻辑分量 |
| CMA43 | 不依赖原生内存布局持久化 |
| CMA44 | 优先复用 Math Integration |
| CMA45 | 首版不强制 Double Precision World |
| CMA46 | SIMD 不默认改变公开布局 |
| CMA47 | 批量优化以 Benchmark 为依据 |
| CMA48 | Caors 不依赖 Granit、Gneiss 或 Jolt |

## 实施与验收
- CMA-A GLM 配置及 ABI；B TRS/Affine/Hierarchy；C Rotation Equivalence；D Projection/Reverse-Z；E AABB/Frustum；F Math Meta/Serialization；G Granit packing；H Gneiss hierarchy；I Jolt conversion；J Native/Web benchmark。
- M = T R S；world = parent × local。Keep World 在逆矩阵或 TRS 分解失败时保持原层级和局部值。
- Reverse-Z 不是唯一默认模式；CAORS-213/215 联合验证透视（含无限远）、视锥及退化边界；Granit 消费者另行验证深度 clear、compare 和 reconstruction。反向正交通过不代表反向透视通过。
- Packed vec3 12B、mat3 36B、mat4 64B、transform 40B 为固定源码配置证据，不代表 GPU ABI。
- 源码 pin 2eb59bee7dd173680b9d712e7d2f4feae54ada1e：math/config.h、transform.h、projection.h（前段）、matrix.h、quaternion.h、geometry/frustum.h。AABB、序列化、Jolt、Shader Layout、CMake 尚待核验。未编译。

## CA-Audit-06 当前源码证据
当前固定源码 math/config.h 再确认 RH_ZO、packed、quaternion 配置；integration/math_serialization.h 已有版本 1 record 注册。未编译；完整 ABI 与 GPU/Jolt 消费仍待验收。
固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`，仅头文件审计。

## CA-Audit-06 第二批：Math / Diagnostics 实现证据
固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`。
- `include/caors/math/transform.h`：已有 TRS、受检分解、仿射逆、法线逆转置；分解拒绝非有限、退化及剪切超容差，负号归 X，重组逐列验证。领域层级事务仍由 Gneiss 管理。
- `include/caors/math/quaternion.h`：受检归一化、最短弧 nlerp；nearly_equal 为分量比较，独立旋转等价待扩展，不改变现有比较。
- `include/caors/math/projection.h` 前 11000 字符及 `tests/math/basic/checked_projection_test.cpp`：普通透视、无限远、正交、视锥提取；受检透视要求 far > near，反向正交边界测试不能证明 Reverse-Z 透视。保留现有接口，核验剩余实现后扩展，联合 Granit 深度状态。
- `src/caors/diagnostics/logger.cpp`、`sink_scope.h`：线程局部接收端链检测 A→B→A，异常配置捕获 formatter/sink 异常，饱和计数；buffer try_lock、容量及文本检查后复制，单消费者入口批次，锁外调用 sink 且队首槽保留至返回。现有静止期配置契约不等于并发 route 替换；不改变已确认扩展要求。
- 未执行编译或测试；AABB、完整 projection、Math 注册、Memory Diagnostics、CMake 和平台证据仍待核验，纳入 CA-Audit-07。无任务关闭。
