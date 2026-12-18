# Kaca 图标

[Kaca.svg](Kaca.svg) 是唯一设计源文件，使用 1024 × 1024 的画布。白色折带和竖线组成 K，薄荷绿方块代表被替换的一个像素。图形由路径、圆角矩形和渐变组成，不依赖字体或外部图片。

修改 SVG 后，在 macOS 的仓库根目录运行以下命令。仅重绘图标需要 Node.js 和 resvg，应用本身和常规打包流程直接使用生成好的资源。

```sh
npm install --prefix build/icon-tools --ignore-scripts --no-audit --no-fund @resvg/resvg-js@2.6.2
bash scripts/icons.sh
```

- `Kaca.icns` 包含 16、32、64、128、256 和 512 像素图层，供 macOS 使用。
- `Kaca.ico` 包含 16、32、64、128 和 256 像素图层，供 Windows 应用、安装器和卸载器使用。
- `Kaca.png` 是 README 使用的 256 像素预览图。

每个尺寸都由 SVG 单独渲染。提交前请在实际大小下检查 16 和 32 像素的轮廓及像素点，并将三份产物与 SVG 一起提交。
