# 参与 Kaca

欢迎提交可复现的缺陷、设计建议和小范围改进。一次 PR 聚焦一个问题。请使用虚构示例，不提交私密截图、证书、密钥或本机路径。安全问题请见 [SECURITY.md](SECURITY.md)。

## 代码结构

- `src/Redact.hpp` 和 `src/Privacy.hpp` 定义遮挡范围、像素替换和校验。
- `src/Editor.hpp`、`src/Interface.hpp` 和 `src/Shortcut.hpp` 处理共用交互、界面与快捷键规则。
- `src/Mac.mm`、`src/MacShortcut.hpp` 和 `src/Windows.cpp` 负责原生截屏、全局热键、设置和剪贴板。

## 本地构建

以下命令从仓库根目录运行。应用本身无需安装开发工具或第三方运行时。

### macOS

安装 Xcode Command Line Tools。开发测试可以使用一次性签名。

```sh
bash scripts/test.sh
KACA_SIGN_IDENTITY=- bash scripts/mac.sh
bash scripts/dmg.sh
```

测试使用模拟画面和独立剪贴板，不主动请求录屏权限。需要手动测试时请检查不同缩放、热键冲突、恢复默认、撤销、取消和粘贴结果。多屏模式只支持鼠标所在的一块屏幕。

临时签名随构建变化，可能需要重新授权。持续开发可设置 `KACA_SIGN_IDENTITY` 指向自己的代码签名身份，或将 [rcodesign 0.29.0](https://github.com/indygreg/apple-platform-rs/releases/tag/apple-codesign%2F0.29.0) 放在 `build/rcodesign`，再运行 `bash scripts/mac.sh`。后者会在 `~/Library/Application Support/KachaBuild/signing` 创建并复用本用户专属的证书和私钥。不要上传该目录。为兼容已有授权，Mac 沿用 `app.kacha.privacyshot` 标识。

### Windows x64

在 macOS 或 Windows Git Bash 使用 Python、Zig 0.14.1 和 NSIS 3。Windows 上如未将 makensis 加入 PATH，请改用它的完整路径。

```sh
python3 -m pip install --target build/tools ziglang==0.14.1
# Windows Git Bash 使用 export ZIG=build/tools/ziglang/zig.exe
bash scripts/windows.sh
makensis scripts/windows.nsi
```

可通过 `ZIG` 指定已有编译器。Windows 安装程序只安装到当前用户目录。卸载前请先退出应用。为兼容旧版，用户偏好继续保存在 `HKCU\Software\FangYin`。

## 测试和发布

修改遮挡逻辑时请增加对照样本，覆盖边缘、重叠、撤销和单像素篡改。涉及快捷键时验证冲突后原热键仍可用，重启后设置保持。提交前检查 [CI](.github/workflows/ci.yml)。

发布前同步更新 Info.plist、App.rc、两端构建脚本、NSIS 版本、README 和 CHANGELOG。以通过 CI 的提交创建 `vX.Y.Z` 标签。只发布从干净源码生成的 DMG、安装版和便携版 EXE 以及 SHA-256 校验文件。发布后重新下载核对摘要。


### 4K 涂抹基准

在 Mac 的仓库根目录执行以下命令。基准使用模拟图像，不读取桌面或系统剪贴板。

```sh
mkdir -p build
clang++ -std=c++17 -O2 -flto -Isrc tests/bench.cpp -o build/bench
build/bench
```

每种笔迹预热一次，报告 11 次测试的中位数。总耗时包括按下鼠标、30 或 600 个轨迹点、松手和复制前校验。系统截屏、界面重绘、PNG 编码与剪贴板写入不计入总耗时。
