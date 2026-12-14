<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors Byte Storage — v0.264
已确认 CBS01–36，细化 CAI01–02 与上游审计 CI04–11。现行行为见
[预算缓冲](../reference/core.md#按容量限制字节缓冲)与[受控写入](../reference/core.md#固定容量的受控写入)。
真实 IO 与传输后端仍须分别验证终态和借用寿命。

- CBS01：保留 memory_block 基础所有权
- CBS02：保留 byte_buffer 通用可变构建
- CBS03：保留 shared_byte_buffer 不可变共享
- CBS04：保留保守 Freeze
- CBS05：不公开清除 Alias 标记证明安全
- CBS06：新增受控独占 Writer
- CBS07：首版固定容量
- CBS08：明确初始化范围
- CBS09：完成后允许转移 Backing
- CBS10：异步 Operation 持有 Writer
- CBS11：Backend 实际结束前不得发布
- CBS12：等待取消不提前释放
- CBS13：Write Lease 按需引入
- CBS14：裸指针寿命不是编译期保证
- CBS15：保留 Memory Budget 基础模型
- CBS16：Reservation 与 Backing 共同保活
- CBS17：Cache Entry 不独占预算责任
- CBS18：不强制所有 Memory Block 内置 Reservation
- CBS19：支持预算型 Backing 组合
- CBS20：先释放实际分配再归还预算
- CBS21：Move Assignment 遵守释放顺序
- CBS22：Slice 不重复计费
- CBS23：零长度 Slice 默认不保活
- CBS24：按明确分配容量计费
- CBS25：扩容计入新旧峰值
- CBS26：Freeze Copy 计入峰值
- CBS27：扩容失败保留旧 Backing 与预算
- CBS28：零拷贝不等于零分配
- CBS29：研究创建 Writer 时准备共享所有权
- CBS30：IO 失败不发布未初始化数据
- CBS31：Gneiss IO 优先拥有型不可变 Buffer
- CBS32：Granit 支持借用及拥有型传输输入
- CBS33：Source Consumed 后可提前释放 CPU Backing
- CBS34：GPU Mapping Lease 不统一为 CPU Buffer
- CBS35：Budgeted Memory Resource 独立审计
- CBS36：CAI01–02 分别验收，零拷贝非正确性门禁

## 实施
保留 byte_buffer 的 writable_alias_ 保守复制。受控写入器由实际 IO 操作独占，等待者通过
共享完成句柄取得结果。后端必须在结束访问后报告实际完成长度。裸指针仍可能逃逸，
无法满足这一约束的后端应在安全时点复制。等待者撤回和后端确认取消的区别见
[取消测试](../../tests/async/runtime/write_completion_test.cpp)。

CAI01-A 现有 Freeze/alias/allocator 测试；B writer；C backing 转移；D 异步取消。CAI02-A reservation 组合；B slice；C 峰值失败；D budgeted resource 研究；E IO/transfer 消费者验收。复制可先满足正确性。

## 共享控制块的准备时机

CAORS-037 选择在写入器创建时准备控制块。若在完成时才创建，后端成功后还可能因分配失败而无法发布。
固定容量允许在交出地址前用长期堆分配载荷与控制块，随后通过共享指针的别名构造交付。
[写入器测试](../../tests/core/byte_buffer/byte_writer_test.cpp)检查地址与完成前后的长期堆分配计数。

提前准备意味着未发布、已放弃或零长度完成的操作也要承担控制块开销。清零整块的成本取决于容量，
即使实际完成的前缀很短也会发生。预算只覆盖载荷容量。控制块创建失败时由局部所有者清理载荷和凭证，
无异常构建不能保证从底层堆耗尽中恢复。普通可增长缓冲继续在冻结时创建控制块。

## 预算资源的计费边界

CAORS-044 首轮研究建议保留显式容量计费。资源包装器放在不同位置，约束的对象也会变化。

- 在缓冲与 Arena 之间拦截请求，可以限制存活请求的字节数，但
  [Arena 的逐块释放](../../src/caors/memory/arena_resource.cpp)不会归还上游分配。
  [缓冲测试](../../tests/core/byte_buffer/byte_buffer_test.cpp)用 tracking_resource 观察到，
  缓冲销毁后凭证用量归零，Arena 执行 release 后上游用量才归零。
- 在 Arena 上游拦截请求，计入的是整块容量及管理分配。预置外部存储绕过上游，
  同一块内的多个缓冲也无法仅凭上游请求分别计费。

若后续需要约束整个资源域的上游分配，再评估资源包装器。先明确计费层次、等价资源跨实例释放、
元数据分配失败与回滚，以及无异常环境下的拒绝方式。避免把同一份预算同时用于缓冲容量和上游分配。
