<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors Byte Storage — v0.264
已确认 CBS01–36；CAI01–02、上游审计 CI04–11 的细化，尚未实现验收。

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
保留 byte_buffer 的 writable_alias_ 保守复制；固定容量 move-only writer 由实际 IO operation 持有，terminal 后验证初始化长度并 finish；不保证裸指针不逃逸。候选 backing 组合 reservation 在 block 之前声明，析构及替换先释放 block 再归还 reservation；不得依赖默认逐成员 move assignment 实现该顺序。共享控制块可预先准备，具体 allocator 与 no-exceptions 待验证。预算首版按请求容量，元数据及 allocator page 单独说明。32 MiB 扩容到 64 MiB 峰值 96 MiB。

CAI01-A 现有 Freeze/alias/allocator 测试；B writer；C backing 转移；D 异步取消。CAI02-A reservation 组合；B slice；C 峰值失败；D budgeted resource 研究；E IO/transfer 消费者验收。复制可先满足正确性。
