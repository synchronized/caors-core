<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors Core / Error / Code Lifetime — v0.264
CCE01–49 已确认。实现与验收证据见[核心任务归档](https://github.com/synchronized/caors-core/blob/9a7537ccc246cf985cc9440ba70d8e3f3e60f40c/docs/records/history/caors-implementation-v0264.md#m3-core)。

- CCE01: 保留 erased_storage 作为非反射擦除存储
- CCE02: 不新增重复通用 Any
- CCE03: Storage 与领域行为操作表分离
- CCE04: 不强制 erased_storage 保存 Type ID
- CCE05: 保留 SBO 及不可移动对象支持
- CCE06: 保留候选构造后替换旧对象语义
- CCE07: Size / Alignment 不等于类型身份
- CCE08: 类型化入口生成匹配的存储及领域操作
- CCE09: Granit Render Feature 复用 Caors 擦除设施
- CCE10: Gneiss Builder / Adapter 复用 Caors 擦除设施
- CCE11: 优先复用 unique_function
- CCE12: 不默认保证 Callable 并发调用安全
- CCE13: Graph Plan 与 Execution 可变状态分离
- CCE14: Const Callable 支持按实际需求研究
- CCE15: 保留 owned_object 独立定位
- CCE16: 完整对象地址与调整后 View 分离
- CCE17: 保留轻量 caors::error；Caors 提供基础 Error/Result，各领域独立定义错误语义；Category 不机械对应 Namespace 或 Target，不建立全局错误枚举（B05-D01）。
- CCE18: 不强制 Error 携带动态诊断数据
- CCE19: 新增或复用拥有型 Diagnostic Report
- CCE20: Diagnostic Report 具有明确容量预算
- CCE21: 支持截断及部分信息缺失
- CCE22: 报告生成失败不覆盖原始错误；允许原因缺失或截断，不新增重复 Diagnostic Result Framework（B05-D02）。
- CCE23: 不默认新增独立 Diagnostic Result 体系
- CCE24: 优先复用 Result 自定义错误类型能力
- CCE25: 成功结果也可以携带 Warning Report；Warning、Fallback、Partial Success 与 Failure 分离，部分成功须由操作契约允许，不新增全局三态 Result（B05-D07）。
- CCE26: Cause Chain 采用有界表达；跨领域按处理语义需要转换，语义充分则原样传播，不逐层强制包装；必要底层原因通过有界 Report 保留，Native Error 在 Backend/Adapter 边界显式转换（B05-D03）。
- CCE27: Logger 不替代可靠错误返回；Error、Report、Logger、Telemetry 分工，不逐层重复记录同一错误；允许诊断去重及限频，不改变操作结果（B05-D08）。
- CCE28: 对象存储寿命与操作代码寿命分离；Identity、Lifetime、Access、Synchronization 独立，借用不默认延寿或授予权限（B03-D02）
- CCE29: 保留底层 shared_library Owner
- CCE30: 不在 Caors 恢复完整 Plugin Manager
- CCE31: 宿主显式管理代码寿命作为基础
- CCE32: 不强制所有擦除对象内置 Code Token
- CCE33: Lifetime Attachment 按实际需求研究
- CCE34: Gneiss Module Generation 管理领域注册寿命
- CCE35: 停止接纳与实际卸载分离
- CCE36: 卸载前处理活动调用及异步工作
- CCE37: 卸载前销毁依赖旧代码的对象
- CCE38: 最后 Token 释放不默认直接卸载 DLL
- CCE39: 实际卸载由合法宿主执行域协调
- CCE40: 长期诊断记录捕获拥有型错误信息或合法保活 Category 及操作代码；跨模块可转换为宿主拥有错误（B05-D09）。
- CCE41: Error Category 名称不等于类别身份
- CCE42: 模块静态字符串不保证跨卸载有效
- CCE43: 异步日志遵守文本及代码寿命
- CCE44: 不新增全局 Code Lifetime Registry

## 实施摘要
正常领域失败以显式 Error/Result 为主，允许受控 Exception；Result 与 noexcept 独立，try_ 表示预期失败有显式路径而非非抛出保证。Adapter、执行设施、C ABI、模块 ABI 与析构/删除器须明确异常边界，不允许异常逃逸禁止传播的边界。无异常构建须具备独立正常失败路径，不假设标准容器分配失败可恢复。区分领域失败、外部输入错误、契约违规及内部不变量失败；Assert 不替代 Release 必要验证，内部不变量失败按领域隔离、停止或 Fatal（B05-D04/D06）。
类型化构建入口生成 storage_ops 与领域操作表；32 字节 SBO 不保证地址稳定，非移动对象使用堆；借用 allocator 和操作代码必须保活至实际清理完成；Payload 存储与共享控制块寿命分别覆盖，存在弱引用时控制块 allocator 必须持续至最后控制块释放。最后共享引用不保证在创建线程释放；领域亲和清理必须可靠接纳并 Drain，不依赖普通业务 post 成功。unique_function 可变调用不保证并发；每次 Graph Execution 独立状态。owned_object 保留完整对象地址及调整后视图。
Error 保持轻量；有界拥有型 report 支持条目、文本预算、parent index、截断/部分缺失；失败不覆盖原错误。报告可作为 [result 自定义错误类型](../reference/error.md#跨模块诊断报告)。长期报告捕获 domain/value/description，不将名称作为类别身份。
宿主关闭接纳、解除注册、排空调用及异步工作、销毁依赖对象、释放 allocator/操作表等，最后在宿主合法执行域卸载。可选 attachment 需验证 move assignment 与活动调用；不强制 token。插件静态字符串在接纳时复制或保活。
## 任务
CAI03-A 存储/Callable 测试；B Granit Feature；C Gneiss Builder；D Graph 并发。CAI04-A Error/Result 审计；B 有界报告；C Shader/Asset 验收。CAI05-A 动态库寿命；B Generation 卸载；C Error/Logger；D 可选 attachment 研究。

## v0.118 — Error API 修订（已确认）
CCE17 保留轻量 error，新增 CCE45–48：CCE45 成员 ok() const noexcept / failed() const noexcept；CCE46 删除 error 的 operator bool 和 succeeded()；CCE47 删除冲突的静态 error::ok()，成功用 error{} 或 errc::success，默认零成功、非零失败及 category 保持；CCE48 审计全部调用点、模板约束、静态工厂和跨模块消费者，result 的 bool 成功语义不变。当前行为见[错误参考](../reference/error.md)。

## v0.119 — Result API（已确认）
CCE49：result<T,E> 提供成员 ok()/failed()，保留 has_value() 和显式 bool（真为成功），移除 succeeded()；保留 caors::ok()/fail() 自由函数。Error 继续遵守 CCE45–48，无 bool。CAORS-050 实施，CAORS-063 消费者验收；当前行为见[result 参考](../reference/error.md#result)。

## 代码寿命附件的适用边界

CAORS-062 本轮保留宿主显式持有库句柄的方式。[动态库回归](../../tests/platform/callback_lifetime/host.cpp)
中，宿主在模块仍加载时释放擦除对象和独占对象，排队回调则把库句柄与载荷一起移入任务。
正常调用和启动前取消均先执行模块析构，再在宿主线程卸载。普通回调和擦除对象无需额外引用计数。
若下游模块代际需要跨执行域延迟卸载，需先确定停止接纳、活动调用排空、移动赋值时旧对象清理
和最终卸载所在的执行域，再评估可选附件。本批不增加通用插件管理器。
