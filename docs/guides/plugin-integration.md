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
| `plugin_library_lease`、`plugin_registration_scope` | 宿主共享库句柄，管理事件连接、已接纳工作、旧视图和擦除值所依赖的资源。 |

宿主若要跨编译器或版本支持插件，需要自行定义稳定的数据表示。传递 CAORS C++ Registry 或对象时，所有模块必须共享同一份 Runtime、兼容的工具链和编译配置。Windows 共享 Debug 使用相同的 `/MDd`，共享 Release 使用相同的 `/MD`，并匹配迭代器调试级别、指针宽度和架构。[跨模块边界](../concepts/module-boundary.md)

## 注册与卸载

1. 宿主打开动态库并保存共享所有者。用双方约定的函数指针类型调用 `find_function`，符号缺失时结束加载。
2. 通过 `registry::create_layer` 创建草稿层，将共享库所有者传入 `registry_layer_options::lifetime_owner`。向模块传入草稿，让它在显式上下文注册类型。
3. 注册成功后才调用 `publish_layer`。注册或发布失败时丢弃草稿，先析构注册记录，再释放模块。
4. 卸载可分离层时，宿主关闭新工作入口并调用 `detach_layer`。等待已进入模块的方法返回，按宿主约定清理任务和服务。旧视图失效，持有注册层的擦除值仍能调用对应的模块析构函数。
5. 释放最后一个依赖模块代码的对象后，由宿主释放库引用。固定到注册表寿命的 `pinned_process` 层拒绝提前分离。

仓内测试宿主使用两个提供类型和 codec 的动态库，以及一个写入草稿后返回失败的动态库。注册函数签名是这些测试模块的私有约定。[跨库注册与释放](../../tests/meta/module_lifetime/host.cpp)

## 宿主显式保活插件对象

宿主须让运行期服务、分配器、借用对象和代码各自覆盖其使用者的寿命。注册数据使用的长期资源应活到最后一个旧视图释放。
在宿主拥有的排队回调中，先声明库句柄，再声明由模块析构的载荷。成员逆序析构，保证析构函数从模块返回后，宿主才释放库句柄。请求进入取消终态后，执行器仍可能持有回调，宿主需要排空队列。[取消与正常执行的动态库回归](../../tests/platform/callback_lifetime/host.cpp)

## Linux 插件符号与卸载

插件目标应设置 `CXX_VISIBILITY_PRESET hidden`、`C_VISIBILITY_PRESET hidden` 和
`VISIBILITY_INLINES_HIDDEN YES`，仅显式导出协议入口，避免不同插件的模板静态模型被动态链接器合并。
使用 GCC 构建可卸载插件时，还应为该目标的 C++ 编译添加 `-fno-gnu-unique`；
GNU unique 符号可能导致 `dlclose` 不执行真实卸载，见 [GCC 编译选项说明](https://gcc.gnu.org/onlinedocs/gcc/Code-Gen-Options.html#index-fno-gnu-unique)。
这些配置属于插件自身的构建约束，不通过 CAORS 链接目标强制修改宿主的全部编译选项。
仓库中的 跨库类型身份与注册层寿命测试模块采用相同约束，并保留类型冲突与真实卸载验证。
