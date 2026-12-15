<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors Namespace & Public API Naming v0.264
已确认 CNP01–36，CNP20 按用户要求采用 Data 默认扁平；具体符号命名已确认。

- CNP01: Namespace 与物理目录独立
- CNP02: 公共 API 默认根 Namespace
- CNP03: 目录不自动创建 Namespace
- CNP04: 独立语义类型优先扁平
- CNP05: 已有领域前缀优先扁平
- CNP06: 复杂内聚 API 家族可独立
- CNP07: 宽泛名称需要领域上下文
- CNP08: 避免无意义重复
- CNP09: 保留有意义前缀；公共后缀默认语义见 [B02](naming.md)，不覆盖 Caors 领域契约
- CNP10: 默认根下最多一级
- CNP11: 复杂子领域允许更深
- CNP12: 不按文件数量划分
- CNP13: Base Core Identity Memory 扁平
- CNP14: Containers 扁平
- CNP15: Math 类型扁平
- CNP16: Math 算法可分组
- CNP17: Execution 扁平
- CNP18: Async 核心扁平
- CNP19: Jobs 保留领域
- CNP20: Data 默认扁平，已确认 value/value_builder/value_path/value_patch 等；实际符号冲突待核验
- CNP21: Meta 保留领域
- CNP22: Serialization 保留领域
- CNP23: Capability 不机械加深
- CNP24: Diagnostics 优先扁平
- CNP25: Platform 优先扁平
- CNP26: Integration 按语义归属
- CNP27: 内部 detail
- CNP28: 唯一正式声明位置
- CNP29: 不长期重复导出
- CNP30: 临时别名明确退役
- CNP31: 核验 ADL 与模板定制
- CNP32: 保持持久化身份
- CNP33: 重新验收 ABI
- CNP34: 公开头文件禁止全局 using namespace
- CNP35: 三个项目共享原则而非固定层级
- CNP36: 新增公共 Namespace 需要依据

## 目标矩阵
根 caors: base, identity, memory, containers, core, execution, async, events, data, diagnostics, platform；math 基础类型根、算法 math；jobs/meta/serialization 保留领域，meta::cap 与 serialization::json/messagepack 按需。Granit GPU 等领域保留；Gneiss world/entity/application 根，asset/ecs/scene 等按语义分组。目录不移动。

## Data
保留 data/ 下 builder.h, identified_sequence.h, numeric.h, patch.h, path.h, value.h（固定 pin 2eb59bee7dd173680b9d712e7d2f4feae54ada1e 树已核验）。正式目标 value/value_path/value_step/value_tag/value_patch/value_builder/value_path_error/value_patch_error；identified_sequence 及其他操作函数逐项审计，Meta native path 保持独立。不得以 using 长期双重导出。逻辑身份、序列化格式不因命名改变。

## 实施
CAORS-000 增加公共声明清单、冲突及调用点审计；独立 CAORS-008（已确认活动任务）执行命名迁移，按模块分批，先确定 canonical 名称、ADL、traits、formatter/hash、导出及 ABI，再协调消费者。Jobs 原计划不重编号。历史示例保留为旧名称，本文目标命名优先；未执行源码修改或测试。

## v0.123 确认记录
CNP01–36（CNP20 Data 扁平）及 value_patch、value_builder、value_path_error、value_patch_error 目标命名确认；CAORS-008 Public Namespace Consolidation 确认。CAORS-000 先做符号清单与冲突审计，008 分批迁移声明、ADL、traits、ABI 与消费者；063/138/241 验收。旧 API 示例仅作历史证据。

## 三项目命名实施
Caors 根：value、value_builder、value_path、value_patch、value_step、value_tag、owned_object、erased_storage、task；meta::any、meta::any_ref、meta::const_any_ref、meta::value_ref；jobs、serialization 保留领域。Gneiss 根 world/entity_id/entity_ref/application/local_transform/world_transform/hierarchy/file_handle/vfs_path；asset/ecs/scene/physics/rendering/protocol/editor 为内聚家族。Granit gpu/render_graph/rendering/platform 为已确认内聚家族（B01-D05）；不导出 rg 别名。跨项目同名类型允许，跨领域明确限定（B01-D06）。具体未确认符号不得当成已实现 API；不建立永久别名。

GC-A02 的目标持久类型身份为 `caors::stable_type_id`，由 Identity 提供。当前 Meta 名称及迁移规则见[Identity 与 Meta 重构规格](meta-identity-refactor.md)。普通实例继续使用 `caors::guid`，不引入通用 stable_id。

## 跨项目公共命名协调（GC-A04, Accepted）
通用命名原则见[公共命名](naming.md)。Caors 保留扁平 namespace 与稳定类型身份约束。
