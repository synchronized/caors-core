<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 动态模块接入与生命周期

Foundation 提供 `platform::shared_library` 打开动态库、查找符号和释放库引用。模块发现、ABI 协商、服务表和生命周期由宿主定义。宿主可通过 `platform::library_errc` 判断失败原因。[动态库错误](../reference/error.md#动态库错误)

## 从 v0.8.0 迁移

| 旧入口 | 宿主迁移方式 |
| --- | --- |
| `caors/plugins.h`、`plugins/abi.h`、`caors_query_plugin` | 宿主与模块共享自有协议头，约定入口名、调用约定、结构大小与版本，并检查构建兼容性。继续加载旧模块的宿主须自行实现匹配的旧协议和 Runtime 兼容策略。 |
| `plugin_binary::load`、`plugin_manager` | 使用 `platform::shared_library::open` 和 `find_function`；宿主决定启动、停止、重载及拒绝加载的条件。 |
| `plugin_host`、服务和日志扩展 | 宿主持有服务表、日志上下文及已借出服务的所有者。关闭新查询后等待借用者退出。 |
| 插件清单、依赖排序 | 宿主解释清单、检查版本范围和依赖环，再按依赖顺序加载模块。 |
| `plugin_library_lease`、`plugin_registration_scope` | 宿主持有库句柄，管理事件连接、已接纳工作、旧视图和擦除值所依赖的资源。 |

宿主若要跨编译器或版本支持插件，需要自行定义稳定的数据表示。传递 CAORS C++ Registry 或对象时，所有模块必须共享同一份 Runtime、兼容的工具链和编译配置。Windows 共享 Debug 使用相同的 `/MDd`，共享 Release 使用相同的 `/MD`，并匹配迭代器调试级别、指针宽度和架构。[跨模块边界](../concepts/module-boundary.md)

## 显式注册与宿主关闭

1. 宿主在启动时打开动态库，保存库句柄，用约定的签名查找注册函数。
2. 向各模块传入同一份待构建的 Registry。所有模块注册成功后冻结它，再为这一代构建序列化 Plan。任一步失败就丢弃候选环境，继续使用原环境。
3. 宿主在同步点切换到新环境。类型和属性视图借用注册代；`plan_set_ref` 持有计划和注册代，`find()` 返回的单个 `plan` 借用计划集。
4. 关闭或重载时，宿主停止向旧模块提交新工作，断开事件，排空已接纳的任务并等待在途回调返回。取消请求发出后，执行器仍可能持有任务闭包。
5. 收回旧视图、计划集的所有副本和注册代，按依赖顺序销毁对象、闭包及其使用的资源。此时才调用 `shared_library::close()` 或让句柄离开作用域。`close()` 的结果表示平台释放库引用的结果；是否已排空由宿主判断。

## 宿主显式保活插件对象

宿主可以将本代的对象、计划、回调和任务放在同一会话作用域内，在会话外持有库句柄。编辑器如果把计划复制给其他面板，也须在关闭前收回该副本。只有应用需要让使用者跨越会话作用域时，才需要自行跟踪这些使用者。[宿主作用域与真实 DLL 卸载用例](../../tests/prototypes/greenfield-p04/host.cpp)

仓内跨库注册测试覆盖两个提供类型和 codec 的动态库，以及一个写入草稿后返回失败的动态库。[跨库注册与释放](../../tests/meta/module_lifetime/host.cpp)

若排队回调需要单独持有库句柄，应先声明句柄成员，再声明依赖插件析构的载荷，使载荷先析构。[取消与正常执行的动态库回归](../../tests/platform/callback_lifetime/host.cpp)

## Linux 插件符号与卸载

插件目标应设置 `CXX_VISIBILITY_PRESET hidden`、`C_VISIBILITY_PRESET hidden` 和
`VISIBILITY_INLINES_HIDDEN YES`，仅显式导出协议入口，避免不同插件的模板静态模型被动态链接器合并。
使用 GCC 构建可卸载插件时，还应为该目标的 C++ 编译添加 `-fno-gnu-unique`；
GNU unique 符号可能导致 `dlclose` 不执行真实卸载，见 [GCC 编译选项说明](https://gcc.gnu.org/onlinedocs/gcc/Code-Gen-Options.html#index-fno-gnu-unique)。
这些配置属于插件自身的构建约束，不通过 CAORS 链接目标强制修改宿主的全部编译选项。
跨库注册测试覆盖显式注册、方法与 Codec 调用，以及宿主持有模块期间的对象析构。
