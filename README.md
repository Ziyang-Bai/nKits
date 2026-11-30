# nKits

[![Build and Release](https://github.com/Ziyang-Bai/nKits/actions/workflows/build.yml/badge.svg)](https://github.com/Ziyang-Bai/nKits/actions/workflows/build.yml)

TI-Nspire CX / CX II 的 Ndless 原生工具集。

下载：[Nightly 测试版](https://github.com/Ziyang-Bai/nKits/releases/tag/nightly)。

## 工具

| 工具 | 用途 |
| --- | --- |
| [nHex](nHex) | 十六进制编辑器|
| [nEdit](nEdit) | 纯文本编辑器|
| [nTexts](nTexts) | 纯文本阅读器 |
| [nSee](nSee) | PNG / JPEG / BMP 图片查看器 |
| [nClock](nClock) | 时钟 |
| [nCapture](nCapture) | 按 **Ctrl+.** 截图 |
| [nProtect](nProtect) | 保护文件浏览器入口 |
| [nHide](nHide) | 隐藏文档 |
| [ThemeEditor](ThemeEditor) | 编辑主题 |
| [TaskManager](TaskManager) | 任务管理器 |
| [nUSB](#nusb) | FAT32 / exFAT U盘读写 |

## 界面与构建

默认界面共用 nTexts 风格的系统字体、配色、整行高亮和底部按键提示，并支持中文界面。nEdit、nHex 及通用工具根据系统语言选择界面语言；nTexts 和 nUSB 保留各自的语言设置。Legacy 和独立旧式界面保留原有语言行为。
`common/draw.*` 提供裁剪文本、UTF-8/UTF-16 转换、分页正文、标题、列表行、文件夹图标和方框勾选式复选框；调用方持有 GC 并负责呈现。文件浏览器使用 `ui_draw_file_row` 对齐图标与文件名，多列和详情行使用 `ui_draw_row_text` 统一居中，带大小列的列表可单独调用 `ui_draw_folder_icon`。文件夹图案采用 [Windows XP 文件夹](https://www.rw-designer.com/icon-detail/26853)的黑白轮廓，标准页面使用 16×16 像素，Legacy 页面使用 12×8 紧凑图案。
`common/ui.*` 提供菜单、可滚动提示、确认框和设置表单。列表文字按系统字形垂直居中；表单的标签和值分行显示，长表单随选中字段滚动。表单使用方向键选择与修改、Enter 编辑、Tab 或“保存”提交、Esc 取消；调用方用局部草稿接收修改后再保存。确认框的短正文支持四个方向键选择，长正文使用上下滚动、左右选择。
画布复制会切换原生绘图上下文；分配时保存并恢复调用者上下文及源 GC 的保存槽、坐标原点。颜色 GC 结束时通过 `ui_gc_finish` 显式恢复调用者端口，使画布释放后系统界面可以继续绘制；驻留绘图使用同一原生端口恢复操作。
字符串编辑共用系统 Unicode 输入框。nClock 日期和时间直接使用该窗口，格式分别为 `YYYY-MM-DD` 和 `HH:MM:SS`；设置子页按 Esc 回到设置列表，再按 Esc 返回大钟。
编辑器、图片和大钟保留专用内容绘制；驻留回调使用原生调用并保持调用方的中断状态。nTexts 保留浅色、深色和护眼主题，以及原有阅读存档格式。nClock 小钟根据实际文本宽度覆盖屏幕。
nEdit 编辑页提供自适应宽度的行号栏、当前行高亮、插入光标及行列状态；正文使用 Regular11 系统字体和共同基线，配平中英文字面，按实际字宽排列，光标和横向滚动使用像素坐标。nHex 编辑页采用偏移、HEX、ASCII 三栏，联动高亮当前字节并标出正在编辑的半字节。两者共用 `common/draw.*` 的编辑页标题与状态栏。
编辑器对象文件依赖头文件与 Makefile，结构布局或构建规则更新后会同步重编译。

### Legacy 页面

`nedit-legacy.tns` 和 `nhex-legacy.tns` 提供原始 NspireIO 像素风页面，界面取自 [`bea0640`](https://github.com/Ziyang-Bai/nKits/tree/bea06400511b72ff12f35c5d857782b9657f97a9)。两者使用当前编辑与安全保存逻辑，可与默认版本同时安装。nEdit-Legacy 保留 ASCII、希腊字母和数学符号像素字库；中文正文使用 nEdit，Legacy 的拼音候选框使用系统字体。

### 编辑器文件关联

nEdit 和 nHex 的打开菜单提供 **文件关联 / File associations**，默认扩展名分别为 `txt` 和 `bin`，可输入其他扩展名；默认页面的编辑菜单也有此入口，Legacy 版本保留像素风菜单。从系统文档列表打开 `笔记.txt.tns`、`数据.bin.tns` 等文件时，Ndless 会将文件路径传给对应编辑器。

关联写入 `ndless.cfg.tns`，绑定当前程序的实际文件名，因此重命名后的编辑器和 Legacy 版本也可注册。已有绑定保持原样；更换已绑定的程序时，可修改对应的 `ext.扩展名=程序名` 条目。扩展名按 Ndless 规则精确匹配大小写，长度为 1–10 字节；`tns` 由 Ndless 保留用于启动程序。程序文件名使用单个配置值，空格和 `#` 可改为短横线或下划线。


### nEdit 拼音与编码

将单独下载的 `nedit-pinyin.tns` 放到 nEdit 同目录，按 **Flag** 切换 English / Pinyin。模块内含简体中文拼音和词频数据；主程序按需加载。连续拼音输入后，Space / Enter 选词，1–5 直接选择，左右翻页，上下选择，Del 删除拼音，Esc 清空，`v` 表示 `ü`。详见[模块说明](nEdit/pinyin/README.md)。

主页或编辑菜单的 **Settings → Input method order** 用左右键循环切换顺序，Enter 打开选项列表；Tab 保存，Esc 取消。打开文件时使用第一个已安装的输入法。设置存于同目录 `nedit-settings.tns`。

支持 UTF-8、UTF-8 BOM、UTF-16 LE/BE、GBK（CP936）及 GB18030-2005。带 BOM 的文件自动识别，其余默认按 UTF-8 打开。编辑菜单的 **Reopen with encoding** 按指定编码重新读取；**Convert and save encoding** 转换并保存。普通保存沿用当前编码；转换失败时保留原文件与编辑缓冲。正文、光标和状态栏的 `U8` 字节数使用内部 UTF-8 表示；磁盘编码另外显示。[编码表说明](nEdit/encoding/README.md)记录映射版本及来源。


构建需要 WSL/Linux、GNU Make、Python 3，以及 Ndless r2023 SDK。
CI 固定使用 Ndless `e52415fb568e92cd36ed049067b3e9c2727b84af`。配置 SDK 的 `PATH` 后运行：

```sh
make test
make VERSION=dev COMMIT=local
```

`make` 同时生成各工具、两个 Legacy 版本、独立拼音模块和诊断程序。Actions 构建产物、标签 Release 和 Nightly 均包含这三个新增 `.tns`；`nedit-notices.zip` 随包提供编码表、拼音词库的来源与许可证通知。


## 许可证

Copyright (c) 2026 Ziyang-Bai. [GNU GPL v3.0](LICENSE)。

- **nClock**：Copyright (c) 2014 Levak. Contributions by Xavier Andreani (2016). GPL v3+。
- **nSee**：Original mViewer_CX, Copyright (c) 2013-2019 Xavier Andréani, JayTe, Excale。
- **nCapture**：Copyright (c) 2013 Levak. LGPL v2+。
- **FatFs**：Copyright (c) 2025 ChaN. [BSD-style 1-clause](nUSB/third_party/fatfs/LICENSE.txt)。
- **NspireIO**：Julian Mackeben / compu、Manfred Becker、totorigolo。[LGPL v2.1+](https://github.com/Vogtinator/nspire-io)。
