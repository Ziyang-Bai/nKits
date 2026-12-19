# nKits

**简体中文** | [English](README.en.md)

[![Build](https://github.com/Ziyang-Bai/nKits/actions/workflows/build.yml/badge.svg)](https://github.com/Ziyang-Bai/nKits/actions/workflows/build.yml)

TI-Nspire CX / CX II 的原生工具集，基于 Ndless SDK 构建。

## 使用

从 [Release](https://github.com/Ziyang-Bai/nKits/releases) 下载需要的 `.tns` 文件，传入已安装 Ndless 的计算器，在「我的文档」中打开。

- 阅读或编辑文本时，将文件命名为 `example.txt.tns`，用 nTexts 或 nEdit 打开。
- 使用拼音输入时，将 `nedit-pinyin.tns` 放在「我的文档」根目录，供 nEdit 和 nConfig 共用。在 nEdit 中按 Flag 切换中英文。

## 工具

| 程序 | 下载文件 | 功能 |
| --- | --- | --- |
| nEdit | `nedit.tns` | 编辑纯文本，支持多种编码、拼音输入、选区和剪贴板 |
| nHex | `nhex.tns` | 按偏移定位，以十六进制或 ASCII 原位编辑字节 |
| nTexts | `nTexts.tns` | 阅读纯文本，支持书签、搜索、章节跳转和进度保存 |
| nSee | `nsee.tns` | 浏览、缩放和平移 JPEG、PNG、BMP 和 DIB 图片 |
| nUSB | `nusb.tns` | 在 USB 存储设备与计算器之间复制、移动文件，支持断点续传和回收站 |
| nConfig | `nconfig.tns` | 调整系统行为和输入法，查看启动耗时与驻留模块 |
| nClock | `nclock.tns` | 显示常驻时钟，设置倒计时 |
| nCapture | `ncapture.tns` | 用快捷键截取系统画面 |
| nProtect | `nprotect.tns` | 为「我的文档」入口设置访问保护 |
| nHide | `nhide.tns` | 访问根目录，移动隐藏文件 |
| ThemeEditor | `themeeditor.tns` | 编辑系统配色 |
| TaskManager | `taskmanager.tns` | 查看系统任务、内存池、事件组和队列 |

nEdit 和 nHex 另提供使用 NspireIO 绘制界面的 `nedit-legacy.tns` 和 `nhex-legacy.tns`。

## 构建

需要 Linux 或 WSL、Ndless SDK、GNU Make、C 编译器和 Python 3。配置好 Ndless 工具链后，在仓库根目录运行：

```sh
make test
make
```

生成的 `.tns` 文件位于各程序目录，拼音模块位于 `nEdit/pinyin/`。清理构建文件：`make clean`。

## 许可证

[GNU GPL v3.0](LICENSE)。各程序及第三方组件的许可说明见对应源码目录。
