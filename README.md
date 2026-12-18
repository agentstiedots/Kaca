<div align="center">
  <img src="assets/Kaca.png" width="112" alt="Kaca 图标">
  <h1>Kaca · 反 AI 截图</h1>
  <p>把要分享的留下，把要保密的擦掉。</p>
  <p><a href="https://github.com/agentstiedots/Kaca/actions/workflows/ci.yml"><img src="https://github.com/agentstiedots/Kaca/actions/workflows/ci.yml/badge.svg" alt="CI"></a>　<a href="https://github.com/agentstiedots/Kaca/releases/latest">下载最新版</a>　·　<a href="CHANGELOG.md">更新日志</a>　·　<a href="LICENSE">MIT License</a></p>
</div>

Kaca 是一款轻量的 macOS 和 Windows 原生隐私截图工具。框选屏幕，画箭头、加文字，涂掉手机号或头像，按回车即可复制。整个过程在本机完成，无需账号、网络或 AI 模型。Kaca 不自动保存截图，也不建立截图历史。

**不可逆像素擦除**指的是复制出去的成图。编辑时可以撤销。复制时，Kaca 用与原图内容无关的不透明颜色替换遮挡区的像素，并校验最终图像。

> **v1.4.2 更新**　换上[全新矢量图标](assets/Kaca.svg)，工具栏跟随选区居中。自由涂抹时只重绘笔头经过的区域，松手和复制前仍会校验遮挡结果。[查看更新日志](CHANGELOG.md)

## 下载与安装

| 平台 | v1.4.2 下载 | 大小（约） | 使用方法 |
| --- | --- | ---: | --- |
| macOS 14+，Apple Silicon / Intel | [通用安装镜像 DMG](https://github.com/agentstiedots/Kaca/releases/download/v1.4.2/Kaca-1.4.2-macOS-universal.dmg) | 161 KiB | 打开镜像，将 Kaca 拖到「应用程序」后启动 |
| Windows 10 1703+ / 11，x64 | [安装程序 EXE](https://github.com/agentstiedots/Kaca/releases/download/v1.4.2/Kaca-1.4.2-Windows-x64-Setup.exe) | 193 KiB | 按当前用户安装，从开始菜单打开，可在系统设置中卸载 |
| Windows x64 免安装 | [便携版 EXE](https://github.com/agentstiedots/Kaca/releases/download/v1.4.2/Kaca-1.4.2-Windows-x64.exe) | 248 KiB | 直接运行，在系统托盘找到 Kaca |

[下载 SHA-256 校验文件](https://github.com/agentstiedots/Kaca/releases/download/v1.4.2/SHA256SUMS.txt) · [所有版本](https://github.com/agentstiedots/Kaca/releases)

升级时请先退出旧版，再安装或替换应用。原有快捷键和隐私设置会保留。

Mac 包使用本地自签名证书，未经 Apple 公证。Windows 包未做 Authenticode 签名。系统可能提示发布者未知或限制启动。请确认下载来源和校验值。也可以[自行构建](CONTRIBUTING.md)。

**Mac 首次使用**时，在「系统设置 → 隐私与安全性 → 录屏与系统录音」中允许 Kaca 截屏。若系统要求退出并重新打开，请按提示操作。Kaca 不采集音频。

## 30 秒上手

1. 按 **Ctrl + Shift + X**，或点击菜单栏 / 托盘图标。拖动框选，按 `A` 可选整个当前屏幕。
2. 按 **M**，沿敏感内容拖动鼠标。按 `1`、`2`、`3` 切换笔头粗细。松手算一笔，按 `Z` 撤销上一笔。
3. 看选区旁的校验结果。按住空格隐藏工具栏，检查是否漏掉边缘、头像或引用消息。
4. 按 **Enter** 或点击「复制」。如果开启了「复制前预览成图」，先点「预览」，检查后按回车确认。在目标应用中按 `⌘ V` 或 `Ctrl + V` 粘贴。

![模拟聊天截图，展示箭头、文字、自由涂抹、三档笔头和遮挡校验结果](preview.png)

### 涂抹、框选与整行遮挡

- **涂抹**适合头像、弯曲笔迹和分散的内容。圆圈显示笔头范围，单击可遮一个点，拖动可连续涂抹。
- **框选**适合整块文字或表格。按 `F` 拖出矩形，马赛克会补齐网格。按 `S` 可改用实色。
- **整行遮挡**会将覆盖范围扩展到选区全宽。如果涂抹时整行都被遮住，按 `P` 改为「原范围」或「扩边 12 px」。范围设置会同步应用到当前截图的全部遮挡，并在后续截图中保留。

### 自定义全局截图快捷键

右键点击菜单栏或托盘中的紫色 K 图标，选择 **设置截图快捷键…**，直接按下新组合。注册成功后自动保存，点击「完成」关闭窗口。点击「恢复默认」可恢复 `Ctrl + Shift + X`。

<img src="assets/shortcut.png" width="396" alt="macOS 快捷键录入面板，显示 Ctrl、Shift 和 X 三个键帽">

字母和数字需搭配 Ctrl、Alt（Mac 上是 Option）或 Mac 的 Cmd，Shift 可选。F1–F12 可单独使用。若系统拒绝注册，Kaca 会保留原快捷键。也可直接点击图标截图。

### 编辑快捷键

| 编辑操作 | 快捷键 |
| --- | --- |
| 移动、拖角调整选区 | `V`，开始标注前可用 |
| 矩形、直线 | `R`、`L`，点色点换色 |
| 箭头 | 按 `W`，从箭尾拖向目标 |
| 单行文字 | 按 `T`，点选区输入。回车确认，Esc 放弃，再按回车复制 |
| 涂抹马赛克 | `M`，按住鼠标拖动或单击点涂。`1`、`2`、`3` 切换细、中、粗，每次松手记一笔 |
| 框选马赛克、实色 | `F`、`S` |
| 隐私设置 | `P` 或绿色盾牌 |
| 撤销 | `Z`、`⌘ Z` 或 `Ctrl + Z` |
| 复制 | `Enter`、`⌘ C` 或 `Ctrl + C` |
| 取消 | `Esc` 或右键 |

## 「反 AI」保护什么？

普通马赛克可能保留每一块的平均颜色。Kaca 按网格位置生成色块，不读取被遮内容来选色。如果两张图只有手机号不同，用同样的笔迹完整遮住号码后，复制出的**整张图像素应完全一致**。

[核心测试](tests/core.cpp)用 1,800 组对照图检查矩形遮挡，用 240 组随机笔迹逐像素核对涂抹范围和输出一致性。[Mac 测试](tests/mac.mm)还会通过独立剪贴板回读 PNG，检查复制成图。

- 只有笔迹完整覆盖的网格才会显示马赛克。圆弧边缘和不足整格的细笔迹用不透明实色填充。
- 马赛克按导出图片的实际像素划分，单块至少 **24 × 24**。边缘余量并入最后一格。整张选区任一边不足 24 像素时，自动改用实色。
- 标注结束和复制前，检查遮挡范围、颜色、尺寸和不透明度。存在遮挡时还会复核待写入剪贴板的 PNG（Mac）或 DIB（Windows）。校验失败会阻止复制。
- 剪贴板只接收合成后的成图，不含可移除的图层或撤销历史。原始文件不受影响。

### 隐私设置

按 `P` 或点绿色盾牌打开设置面板。

![隐私设置面板，示例开启了两个复制保护选项](privacy.png)

| 设置 | 效果 |
| --- | --- |
| 原范围 | 涂抹沿笔迹覆盖，框选马赛克补齐整块 |
| 扩边 12 px（默认） | 向四周各扩展 12 个输出像素，减少边缘残留 |
| 整行遮挡 | 覆盖选区全宽，上下各多遮 12 像素，隐藏字段长度和同行线索 |
| 未打码禁止复制（默认关） | 至少保留一处马赛克或实色才能复制，画框和画线不计入 |
| 复制前预览成图（默认关） | 再次按回车确认，Esc 返回编辑 |

> **校验只覆盖你标记的区域。** Kaca 不自动查找敏感信息。人或 AI 仍可从头像、引用消息、长度和上下文推测内容。分享前请检查是否漏遮。系统或第三方剪贴板的历史与同步设置仍然生效。

## 参与项目

[构建与贡献指南](CONTRIBUTING.md) · [报告问题](https://github.com/agentstiedots/Kaca/issues/new/choose) · [安全报告](SECURITY.md) · [MIT 许可证](LICENSE)

Kaca is a native, offline screenshot tool for macOS and Windows. It replaces redacted pixels with opaque, source-independent colors and checks the flattened image before copying.
