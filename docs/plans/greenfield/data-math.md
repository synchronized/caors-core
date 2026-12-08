---
document_id: caors.greenfield.data-math-design
version: "0.07"
design_status: candidate
implementation_status: not_started
validation_status: not_validated
updated: 2026-12-06
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Data / Math 详细设计

本设计中的候选接口按[本版延期项](../greenfield-architecture.md#候选能力的延期条件)确定 v0.10 验收范围。

## Data：不可变逻辑模型

依赖 Base、Memory、Containers、Identity、Core；禁止 Meta、Serialization。内部 value/node → 标量及容器；builder → value；path → value；patch → path/value；diff → patch。公共命名空间 data。

值种类：null、bool、i64、u64、f32、f64、UTF-8 string、bytes、guid、record、sequence、map、identified_sequence、tagged。record 键为 UTF-8 字符串，唯一且按字节排序；map 初版仅支持 string/i64/u64/guid 键，类型参与排序；sequence 保序；identified_sequence 元素带唯一非 nil GUID，身份与位置分离。不存在隐式原生指针或对象。数值种类参与相等；f32/f64 分别保留种类，允许 NaN 和正负无穷；同种类 NaN 逻辑相等，正负零逻辑相等，正负无穷不相等；跨种类不相等。原始 NaN payload 与负零位模式是否保留另行定义，不承诺位级往返，显式精确转换检查范围及精度。哈希与相等一致，持久摘要由规范编码定义而非内部 hash。

节点不可变，采用引用计数共享，发布后不得有可写别名；builder 拥有临时可变结构，freeze 验证后发布；失败保持 builder 可用或明确失效，不发布部分结果。节点借用资源活过所有共享值；跨资源 clone 显式深复制。限制深度和节点数，避免恶意输入与递归析构栈溢出；实现须证明有界或迭代销毁。禁止循环节点。

Path 使用类型化 segment（record key、map key、index、element GUID、tagged_payload），不把字符串解析规则当核心模型。Patch 操作 add/remove/replace/move/test，顺序执行于私有候选根，任一失败返回操作索引与路径，旧根不变；move 禁止移入自身后代。数组索引按当前中间状态解释。Diff 固定键遍历顺序，身份序列按 GUID 匹配，普通序列初版允许整体替换，限制计算预算。超限时返回错误，由宿主决定是否另存快照。补丁长度无需最短。逆操作必须记录旧值，不能自动推断任意逆 patch。

Map 键的验收覆盖两个方向：布尔值可作为条目值；将布尔值用作键时，构造失败且不发布结果。新格式读入布尔键时按非法键处理，不隐式转换。版本兼容范围见 [v0.10.0 交付条件](../../versions/v0.10.0.md)。

验收：V-D01 相等/hash、数值边界、UTF-8；V-D02 冻结别名、共享资源寿命；V-D03 patch 失败原子性、diff 重放、身份移动、预算与深度。热路径不要求 DOM。

### Tagged 与浮点验收（ADR-001）

V-D04、V-D05 的安装包验证与跨格式差异见 [P12 记录](../../records/2026-12-07-greenfield-p12.md)。

Tagged 是逻辑值，包含标签与必需 payload；标签类型及变更规则待核对 0.9.0。相等与 hash 同时考虑标签及 payload。显式路径段 `tagged_payload(预期标签)` 在标签匹配时可进入或替换 payload；标签不匹配时返回路径失配，禁止删除必需的 payload。同标签 Diff 可递归，不同标签默认整体替换。Patch 失败不改变原根。Test 与 Diff 使用逻辑相等。

- V-D04：原生 float scale=1.25f → capture f32 → 无损 profile encode/decode → f32 → restore float；另测 f64、NaN、±Inf、±0，hash 与相等一致。
- V-D05：对 `tagged(engine.transform, record{position:record{x:f32(1)}})`，沿 `[tagged_payload(engine.transform), field(position), field(x)]` 将 x 替换为 `f32(10)`，验证标签保持、旧根不变、Diff 重放及 Schema 校验。将同一 Patch 应用于标签为 `engine.pose`、payload 完全相同的值，应在第一个路径段报告标签失配，整个 Patch 失败，目标值保持原样。另测错误字段路径及删除必需 payload 的拒绝行为。标签文本仅为示意。

## Math

纯计算依赖 Base/GLM，SIMD 可选实现依赖 Platform。公共 vec/mat/quat/transform/aabb/ray/sphere/frustum；GLM 配置由 Math target 统一，禁止消费者混用不一致宏。右手系，列向量，矩阵 m[col][row]，组合 A*B 表示先 B 后 A，角度弧度，深度 [0,1]，四元数构造 wxyz；不承诺 GLM 内存排列。坐标轴方向由宿主约定，不强制游戏世界 up 轴。

normalize 零长度、inverse 奇异矩阵、退化投影等提供 checked 入口；unchecked 入口明确前置条件。几何边界默认闭区间，射线参数 t>=0，方向不要求单位化但距离需区分 t；epsilon 由操作或调用者明确，不能全局隐式替代精确相等。受检路径拒绝 NaN 和无穷输入，透视投影的正无穷远面是明确支持的例外；不保证跨平台位级确定性。SIMD dispatch 检查 CPU 与 OS 状态，标量回退；不把高指令集编译选项传播全库。

验收 V-MATH01 变换组合、投影近远平面、四元数顺序；V-MATH02 退化输入、边界相交；V-MATH03 标量/SIMD 容差、无 GLM 消费。数学反射与编码只在 Integration。
