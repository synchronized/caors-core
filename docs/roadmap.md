<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 路线图

以下方向尚未承诺交付时间。可用能力见[模块参考](reference/README.md)。

- [运行绑定、跨线程事件和原生值访问](design/README.md)需要具体使用场景和可复现实验。
- 宿主工程需要独立验证真实资产、异步任务与场景关闭。基础库的 Web 测试只覆盖自身的单线程契约。
- 扩大无异常配置覆盖前，需要验证任务调度、取消、失败处理与跨库链接。

## 发布自动化

[下载复核](../scripts/verify_release_download.py)可检查已发布文件。候选准备、固定提交、生成清单和发布仍按[人工流程](engineering/release.md)执行。后续自动化应保留公开发布授权和制品一致性检查。
