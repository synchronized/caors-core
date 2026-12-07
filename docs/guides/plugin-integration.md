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

## 共享原生类型

宿主和插件在共同协议头里声明业务类型，例如 `player`。宿主在首次使用它之前签发键，并把键传给每次加载的插件。插件入口先绑定，再创建该类型的对象、描述符或能力。

```cpp
// 宿主启动
auto player_key = caors::identity::declare_shared_type<player>();
// 在插件的初始化入口，player_key 由宿主传入
auto result = caors::identity::bind_shared_type(player_key);
```

签发返回空键表示本模块已经给该类型分配了私有编号。绑定结果 `added` 或 `duplicate` 表示可以使用共同身份，`missing` 表示空键，`conflict` 表示先前已经取得另一身份。绑定失败时保留原编号。各类型分别决定登记时机，避免在插件静态初始化中提前查询需要绑定的业务类型。插件真正卸载时，其私有槽位随映像释放；重载时重新传入宿主保留的键。

`bool`、`int`、`unsigned int`、`float`、`double` 和八种固定宽度整数可直接跨模块交换；同一 ABI 上的类型别名共用编号。CAORS 提供的内建能力也可直接跨模块调用。宿主可通过 sequence 等能力操作插件持有的容器；要按具体 C++ 容器类型提取值，须先为该具体类型建立共同身份。

## 显式注册与宿主关闭

1. 宿主在启动时打开动态库，保存库句柄，用约定的签名查找注册函数。
2. 向各模块传入同一份待构建的 Registry。所有模块注册成功后冻结它，再为这一代构建序列化 Plan。任一步失败就丢弃候选环境，继续使用原环境。
3. 宿主在同步点切换到新环境。使用旧视图或 Plan 的调用方须保留相应注册代的所有者。
4. 模块保持加载到宿主退出。关闭时停止接纳工作并等待调用完成，释放依赖模块的对象、回调、Plan 和 Registry，最后释放库句柄。

仓内测试宿主使用两个提供类型和 codec 的动态库，以及一个写入草稿后返回失败的动态库。注册函数签名是这些测试模块的私有约定。[跨库注册与释放](../../tests/meta/module_lifetime/host.cpp)

## 宿主显式保活插件对象

宿主须让运行期服务、分配器、借用对象和代码各自覆盖其使用者的寿命。注册数据使用的长期资源应活到最后一个旧视图释放。
在宿主拥有的排队回调中，先声明库句柄，再声明由模块析构的载荷。成员逆序析构，保证析构函数从模块返回后，宿主才释放库句柄。请求进入取消终态后，执行器仍可能持有回调，宿主需要排空队列。[取消与正常执行的动态库回归](../../tests/platform/callback_lifetime/host.cpp)

后台读档任务需要持有 `serialization::plan_set_ref`。任务从中取得的 `plan` 借用计划集，计划集持有冻结的注册代；宿主另行持有动态库。准备卸载时，先关闭插件任务的接纳，等在途的读档回调返回并销毁原生对象，再释放最后一份计划集。注册代的元数据也可能在插件中析构。所有这些步骤完成后，宿主才能关闭动态库。游戏拒绝存档字段时也走同一排空顺序。[线程池中读档与卸载](../../tests/serialization/plugin_lifetime/host.cpp)

## Linux 插件符号与卸载

插件目标应设置 `CXX_VISIBILITY_PRESET hidden`、`C_VISIBILITY_PRESET hidden` 和
`VISIBILITY_INLINES_HIDDEN YES`，仅显式导出协议入口，避免不同插件的模板静态模型被动态链接器合并。
使用 GCC 构建可卸载插件时，还应为该目标的 C++ 编译添加 `-fno-gnu-unique`；
GNU unique 符号可能导致 `dlclose` 不执行真实卸载，见 [GCC 编译选项说明](https://gcc.gnu.org/onlinedocs/gcc/Code-Gen-Options.html#index-fno-gnu-unique)。
这些配置属于插件自身的构建约束，不通过 CAORS 链接目标强制修改宿主的全部编译选项。
跨库注册测试覆盖显式注册、方法与 Codec 调用，以及宿主持有模块期间的对象析构。
