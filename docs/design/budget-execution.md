<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors Budget / Execution — v0.264
状态：已确认 CBE01–42；实现与验收未完成。细化 CAI06–07/13。

| ID | 契约 |
|---|---|
| CBE01 | 保留同步 Memory Budget；Reservation 为唯一额度所有权，移动不重复归还；Split/Merge 按需研究，不冻结 API。Allocation、Reservation、Residency、Retention、Cache、Throughput 分离；数量限制独立于字节额度。 |
| CBE02 | Memory 不反向依赖 Async Runtime |
| CBE03 | 支持动态 Limit |
| CBE04 | 降低 Limit 不撤销既有 Reservation |
| CBE05 | 允许 Overcommitted |
| CBE06 | 动态 Limit 与接纳线性化 |
| CBE07 | 防止下溢溢出 |
| CBE08 | 一致 Budget Info Snapshot；Reserved、Allocated、Logical、Resident、Pinned、Reclaimable、Pending Retirement 指标可重叠，不直接求和。 |
| CBE09 | 不决定驱逐对象；Caors 保持单一 Limit，Soft Limit 由领域负责。不强制 Budget-aware Allocator；承诺硬预算须覆盖实际相关分配。 |
| CBE10 | 异步等待独立 Integration |
| CBE11 | 不阻塞 Worker |
| CBE12 | 不使用 Yield 循环 |
| CBE13 | Reservation 唯一交付 |
| CBE14 | CAI06 与 CAI23 联合研究 |
| CBE15 | 不强制 Unique Operation |
| CBE16 | Grant Cancel Close 明确竞争 |
| CBE17 | 未交付额度安全归还 |
| CBE18 | Grant Before Resume |
| CBE19 | 不默认唤醒所有等待者 |
| CBE20 | 首版 FIFO |
| CBE21 | 明确队首阻塞 |
| CBE22 | 有限绕过后续优化 |
| CBE23 | 业务优先级领域管理 |
| CBE24 | 超大申请默认拒绝 |
| CBE25 | 等待 Limit 增长显式策略 |
| CBE26 | 原始同步 Budget 不保证公平 |
| CBE27 | 公平需要统一 Admission |
| CBE28 | 不建立复杂预算树或自动额度借贷；Composition Root 协调配置，汇总统计不等于全局硬约束。 |
| CBE29 | 多预算 Try-all/Rollback |
| CBE30 | 不持部分临时预算无限等待；Try-all 不承诺全局原子可见，失败归还临时额度，重试有进展或失败策略；不强制释放合法 Current、Snapshot 或在途资源。 |
| CBE31 | 保留 executor_ref |
| CBE32 | 保留 Permit 单次消费 |
| CBE33 | 第三方复用 JOB-020–021 |
| CBE34 | IO Backend 不强制 Executor |
| CBE35 | 宿主优先 Manual Executor |
| CBE36 | 挂起前准备续体容量 |
| CBE37 | 不持预算锁执行用户回调 |
| CBE38 | 等待队列独立容量 |
| CBE39 | Waiter Operation Continuation Backing 预算分离 |
| CBE40 | 关闭取消不破坏已交付额度 |
| CBE41 | 等待队列不强制释放业务内存；必要完成及清理不得依赖已耗尽的业务额度，预备记录或独立有界容量等实现待核验。 |
| CBE42 | 动态 Limit 与异步等待分别验收 |

## 实施摘要
动态 limit 与 reserve 同步线性化，首版可用 mutex；available 在 used >= limit 时为 0，否则为 limit-used（无符号减法前比较），降额不撤销凭证。等待队列固定容量，FIFO，超限默认拒绝；降额后队首超限须按明确策略处理。释放/增额触发有界推进，先预留再交付，取消与 grant 唯一仲裁；未交付 reservation 归还，锁外投递。单消费者 completion 研究与 CAI23 协调。原始 try_reserve 不保证公平。多预算 try-all 失败回滚，不持部分额度挂起。宿主 manual_executor 软时间预算；libuv/GPU 回调报告终态，不必实现 executor。第三方 permit 复用 JOB-020/021。

## 任务
CAI06-A 状态机；B 取消关闭竞争；C FIFO/容量；D 唯一交付；E IO/Chunk 验收。CAI07-A 动态 limit；B 快照/超额；C 并发测试。CAI13 复用 JOB-020/021。固定额度等待可独立实施。测试包括降额竞争、超限、取消前后、关闭、额度归还、无丢失唤醒、Web 非阻塞。补充验收：Reservation 移动及分配失败归还、多预算第二项失败、Grant/Cancel 竞争、Waiter 满、超额拒绝、耗尽时清理、并发上下溢；具体 API 待验证。
