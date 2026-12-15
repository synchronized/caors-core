<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors Diagnostics / Logging v0.264
CDL01–80 已确认。当前公共接口与缓冲边界见[日志参考](../reference/diagnostics.md#频道和路由)。

- CDL01: 共享通用日志基础设施
- CDL02: 继承 Gneiss 结构化体验
- CDL03: Logger 非服务所有者
- CDL04: 支持 CPP 静态 Logger
- CDL05: constexpr 初始化目标
- CDL06: 静态构造无分配
- CDL07: 不依赖服务初始化顺序
- CDL08: 静态文本寿命明确
- CDL09: 动态名称及显式绑定
- CDL10: Logger/Bound Logger 分离，具体类型契约见 CDL41–45
- CDL11: 默认及显式路由并存
- CDL12: 默认路由不拥有服务
- CDL13: 保留 Default Service Binding
- CDL14: 非通用 Service Locator
- CDL15: Channel 独立于 Source/Category
- CDL16: 自动注入 Channel
- CDL17: 分层 Channel 过滤
- CDL18: 轻量 Correlation Context
- CDL19: Context 非领域身份
- CDL20: 跨异步明确传递
- CDL21: Caors Error Code
- CDL22: 异步保活文本及错误信息
- CDL23: 结构化 API
- CDL24: 格式化 API
- CDL25: Lazy Formatter
- CDL26: Best-effort
- CDL27: 隔离格式化及 Sink 故障
- CDL28: 非可靠业务错误通道；不逐层重复记录同一传播错误，独立系统事件仍可记录；诊断去重、限频不改变操作结果（B05-D08）
- CDL29: 数量及字节预算
- CDL30: 可观察丢弃及失败计数
- CDL31: 优先复用 Log Buffer
- CDL32: 同步分发
- CDL33: 宿主 Pump
- CDL34: 可选后台分发
- CDL35: Web 不强制线程
- CDL36: Close/Drain
- CDL37: 不强制依赖 Async/Jobs
- CDL38: Logger 与 Trace 分离
- CDL39: GPU Metrics 非普通日志
- CDL40: 退役 Gneiss 重复基础设施

## API 与边界
静态 logger 为轻量发射入口；显式绑定支持动态名称。默认路由不拥有服务。结构化 message_view 包含 context、severity、source、category、message、result；record 独立保存 channel、sequence、timestamp、thread。异步记录复制文本，错误类别须保活或转换为拥有数据。同步、宿主 drain、可选后台 drain 共用基础设施。

## 验证
静态初始化/析构、路由并发替换、过滤、重入、队列满、字节预算、无异常、Web 无线程、关闭排空、跨动态库唯一默认路由。具体实现尚未冻结。

## 已确认实现契约 CDL41–80
- CDL41: 静态 Logger 与 Bound Logger 独立具体类型
- CDL42: 共享发射 API
- CDL43: 静态 Logger 不含 service weak_ptr
- CDL44: 静态 Channel 编译期寿命约束
- CDL45: 不强制 Channel 为模板参数
- CDL46: 单次发射优先解析一次 Route
- CDL47: Route Lease 保证发射状态寿命
- CDL48: Atomic Raw Pointer 不单独保证寿命
- CDL49: 首版正确性优先于 lock-free
- CDL50: 路由优化依赖 benchmark
- CDL51: 保守快速 severity gate
- CDL52: 禁用日志不执行内部格式化
- CDL53: Lazy Formatter 避免实参计算
- CDL54: 最长分段前缀匹配
- CDL55: 不强制全局 Channel Registry
- CDL56: Sink 可进一步过滤
- CDL57: 固定槽 Buffer 首版
- CDL58: 接纳后默认无动态文本分配
- CDL59: 可变长度存储后续优化
- CDL60: 明确 Drop/Truncate
- CDL61: 截断可观察
- CDL62: UTF-8 截断合法
- CDL63: 大型报告独立
- CDL64: 丢弃原因计数
- CDL65: 高等级保留容量可选
- CDL66: Fatal 不替代故障状态
- CDL67: Drain 有界批次
- CDL68: Flush 接纳水位
- CDL69: Flush 与物理持久化分离
- CDL70: Close 停止接纳
- CDL71: 按关闭策略处理已接纳日志
- CDL72: Web 非阻塞 Flush/Close
- CDL73: 静态 Logger 跟随新默认 Route
- CDL74: Bound Logger 不自动切换
- CDL75: 跨动态库部署契约
- CDL76: Header Singleton 不保证跨 DLL 唯一
- CDL77: 插件记录遵守代码寿命
- CDL78: 不重复维护日志队列
- CDL79: 普通日志与可靠报告分离
- CDL80: 热路径性能验收

静态 logger 与 bound_logger 共享结构化、格式化、lazy API。首版可用 mutex + weak_ptr 获取短期 route lease；不持锁执行用户 formatter/sink。关闭先停止接纳，解除路由，等待在途发射及回调，排空并刷新 sink；Web 以宿主推进及可观察完成状态实现，不阻塞宿主线程（CDL72）。Flush 水位须覆盖已接纳记录的连续终态，不等同于 fsync。固定槽复制所有借用字段；错误类别跨卸载须拥有化或保活。静态文本类型具体实现待编译验证。

## CA-Audit-06 当前源码证据
现有 logger 是宿主持有同步入口；log_buffer 固定槽、均分文本、超限或竞争整条丢弃。目标 CDL 静态 emitter、route lease、结构化字段、截断与水位仍需扩展；不替换现有同步交付。
固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`，仅头文件审计。

## CA-Audit-06 第二批：Math / Diagnostics 实现证据
固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`。
- `include/caors/math/transform.h`：已有 TRS、受检分解、仿射逆、法线逆转置；分解拒绝非有限、退化及剪切超容差，负号归 X，重组逐列验证。领域层级事务仍由 Gneiss 管理。
- `include/caors/math/quaternion.h`：受检归一化、最短弧 nlerp；nearly_equal 为分量比较，独立旋转等价待扩展，不改变现有比较。
- `include/caors/math/projection.h` 前 11000 字符及 `tests/math/basic/checked_projection_test.cpp`：普通透视、无限远、正交、视锥提取；受检透视要求 far > near，反向正交边界测试不能证明 Reverse-Z 透视。保留现有接口，核验剩余实现后扩展，联合 Granit 深度状态。
- `src/caors/diagnostics/logger.cpp`、`sink_scope.h`：线程局部接收端链检测 A→B→A，异常配置捕获 formatter/sink 异常，饱和计数；buffer try_lock、容量及文本检查后复制，单消费者入口批次，锁外调用 sink 且队首槽保留至返回。现有静止期配置契约不等于并发 route 替换；不改变已确认扩展要求。
- 未执行编译或测试；AABB、完整 projection、Math 注册、Memory Diagnostics、CMake 和平台证据仍待核验，纳入 CA-Audit-07。无任务关闭。
