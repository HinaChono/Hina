# Contributing to Hina

感谢你愿意为 Hina 做贡献。请先阅读已批准的设计文档与相关规范。

## 许可

- 项目许可证为 **GPL-3.0-or-later**。
- 提交即表示你同意以 GPL-3.0-or-later 授权你的贡献（入站=出站），不要求 CLA。
- 每个提交必须带 **Developer Certificate of Origin 1.1** sign-off：`git commit -s`。不附 sign-off 的提交不会被合并。
- 新增手写源码/构建脚本请加 SPDX 头：`SPDX-License-Identifier: GPL-3.0-or-later`（测试 fixtures 等由 `REUSE.toml` 统一标注）。

## 开发规则

- 产品源码最终全部使用 Hina；仅 `bootstrap/` 允许临时 C++20 Stage 0 引导代码，不得引入第三方编译器/UI/渲染库。
- 遵循已批准设计；需要变更语言/ABI/平台底线等行为时先开 issue / RFC，得到维护者确认后再实现。
- 运行全部测试并通过后再提交；保持测试输出干净。
- 不提交生成物、构建目录、凭据或个人数据。

## 视觉与 Hina-UI

- Hina Design Language 0.1 的规范真源是已批准的 HTML 视觉评审稿（见 Hina-UI 仓库）。
- 任何视觉改动先改 HTML 评审稿并获所有者确认，再同步引擎实现；禁止实现与评审稿各走一套。

## 报告问题

请提供复现步骤、期望与实际结果、平台/版本、最小样例。安全问题请勿公开披露细节，先联系维护者。
