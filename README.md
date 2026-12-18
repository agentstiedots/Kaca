<div align="center">
  <img src="assets/Kaca.png" width="112" alt="Kaca 图标">
  <h1>Kaca · 反 AI 截图</h1>
  <p>把要分享的留下，把要保密的擦掉。</p>
  <p><a href="https://github.com/agentstiedots/Kaca/actions/workflows/ci.yml"><img src="https://github.com/agentstiedots/Kaca/actions/workflows/ci.yml/badge.svg" alt="CI"></a>　<a href="https://github.com/agentstiedots/Kaca/releases/latest">下载最新版</a>　·　<a href="CHANGELOG.md">更新日志</a>　·　<a href="LICENSE">MIT License</a></p>
</div>

Kaca 是一款 macOS 和 Windows 原生隐私截图工具。框选、画框、画线、打码，按回车复制。图片只在本机处理，无需账号、网络或 AI 模型。应用不自动保存截图，也不建立截图历史。

**不可逆像素擦除**是 Kaca 的产品原则。编辑时可以撤销。复制时，实色和马赛克会用与原图无关的不透明颜色替换覆盖范围内的像素。即使拿到生成色块的代码，也无法仅从这些色块确定原文。

![使用模拟聊天内容演示 Kaca 的标注、打码和校验结果](preview.png)

## 下载与安装

| 平台 | v1.3.0 | 使用方法 |
| --- | --- | --- |
| macOS 14+，Apple Silicon / Intel | [通用安装镜像 DMG](https://github.com/agentstiedots/Kaca/releases/download/v1.3.0/Kaca-1.3.0-macOS-universal.dmg) | 打开镜像，将 Kaca 拖到「应用程序」后启动 |
| Windows 10 1703+ / 11，x64 | [安装程序 EXE](https://github.com/agentstiedots/Kaca/releases/download/v1.3.0/Kaca-1.3.0-Windows-x64-Setup.exe) | 按当前用户安装，从开始菜单打开，可在系统设置中卸载 |
| Windows x64 免安装 | [便携版 EXE](https://github.com/agentstiedots/Kaca/releases/download/v1.3.0/Kaca-1.3.0-Windows-x64.exe) | 直接运行，在系统托盘找到 Kaca |

[下载 SHA-256 校验文件](https://github.com/agentstiedots/Kaca/releases/download/v1.3.0/SHA256SUMS.txt) · [所有版本](https://github.com/agentstiedots/Kaca/releases)

Mac 包使用本地自签名证书，未经 Apple 公证。Windows 包未做 Authenticode 签名。系统可能提示发布者未知或限制启动。请确认下载来源和校验值。也可以[自行构建](CONTRIBUTING.md)。

**Mac 首次使用**时，在「系统设置 → 隐私与安全性 → 录屏与系统录音」中允许 Kaca 截屏。若系统要求退出并重新打开，请按提示操作。Kaca 不采集音频。升级前请先退出旧版，避免两个进程争用快捷键。

## 30 秒上手

1. 按 **Ctrl + Shift + X**，或点击菜单栏 / 托盘图标。拖动选择区域，按 `A` 可选整个当前屏幕。
2. 按 **M** 拖过敏感内容，或按 **S** 使用实色。按 **P** 可以扩大遮挡范围、开启复制保护。
3. 查看选区旁的校验结果。按住空格隐藏工具栏，检查边缘和上下文。
4. 按 **Enter** 复制，在目标应用中按 `⌘ V` 或 `Ctrl + V` 粘贴。

### 自定义全局截图快捷键

右键点击 Kaca 图标，选择 **设置截图快捷键…**。勾选修饰键，选择字母、数字或 F1–F12，点「保存」后立即生效，重启后保留。点「恢复默认」再保存可恢复初始组合。

字母和数字要搭配 Ctrl、Alt（Mac 上是 Option）或 Mac 的 Cmd，Shift 可选。功能键可单独使用。部分组合由系统保留。注册失败时会保留原快捷键，仍可点击图标截图。

| 编辑操作 | 快捷键 |
| --- | --- |
| 移动、拖角调整选区 | `V`，开始标注前可用 |
| 矩形、直线 | `R`、`L`，点色点换色 |
| 马赛克、实色 | `M`、`S` |
| 隐私设置 | `P` 或绿色盾牌 |
| 撤销 | `Z`、`⌘ Z` 或 `Ctrl + Z` |
| 复制 | `Enter`、`⌘ C` 或 `Ctrl + C` |
| 取消 | `Esc` 或右键 |

## 「反 AI」保护什么？

普通的分块平均会把原有颜色信息带入输出。Kaca 的马赛克颜色只取决于网格位置。假设两张图仅有手机号不同，使用相同选区、相同标记完整遮住号码后，输出的**整张图片像素**应完全一致。[对照测试](tests/core.cpp)覆盖了 1,800 组这样的输入变化。

- 马赛克按导出图片的实际像素划分，单块至少 **24 × 24**。边缘余量并入最后一格。整张选区任一边不足 24 像素时，自动改用实色。
- 标注结束和复制前，检查遮挡范围、颜色、尺寸和不透明度。存在遮挡时还会复核待写入剪贴板的 PNG（Mac）或 DIB（Windows）。校验失败会阻止复制。
- 剪贴板只接收合成后的成图，不含可移除的图层或撤销历史。原始文件不受影响。

![隐私设置面板，示例开启了两个复制保护选项](privacy.png)

| 设置 | 效果 |
| --- | --- |
| 原范围 | 实色按框选范围覆盖，马赛克补齐整块 |
| 扩边 12 px（默认） | 向四周各扩展 12 个输出像素，减少边缘残留 |
| 整行遮挡 | 覆盖选区全宽，上下各多遮 12 像素，隐藏字段长度和同行线索 |
| 未打码禁止复制（默认关） | 至少保留一处马赛克或实色才能复制，画框和画线不计入 |
| 复制前预览成图（默认关） | 再次按回车确认，Esc 返回编辑 |

> **校验只覆盖你标记的区域。** Kaca 不自动查找敏感信息。人或 AI 仍可从头像、引用消息、长度和上下文推测内容。分享前请检查是否漏遮。系统或第三方剪贴板的历史与同步设置仍然生效。

## 参与项目

[构建与贡献指南](CONTRIBUTING.md) · [报告问题](https://github.com/agentstiedots/Kaca/issues/new/choose) · [安全报告](SECURITY.md) · [MIT 许可证](LICENSE)

Kaca is a native, offline screenshot tool for macOS and Windows. It replaces redacted pixels with opaque, source-independent colors and checks the flattened image before copying.
