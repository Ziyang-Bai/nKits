# nKits

[![Build](https://github.com/Ziyang-Bai/nKits/actions/workflows/build.yml/badge.svg)](https://github.com/Ziyang-Bai/nKits/actions/workflows/build.yml)

TI-Nspire CX / CX II 的原生工具集，基于 Ndless SDK 构建。

## 使用

从 [Release](https://github.com/Ziyang-Bai/nKits/releases) 下载需要的 `.tns` 文件，传入已安装 Ndless 的计算器，在「我的文档」中打开。

- 阅读或编辑文本时，将文件命名为 `example.txt.tns`，用 nTexts 或 nEdit 打开。
- 使用拼音输入时，将 `nedit-pinyin.tns` 放在「我的文档」根目录，供 nEdit 和 nConfig 共用。在 nEdit 中按 Flag 切换中英文。

### nConfig 系统集成

CX II / CX II CAS（OS 6.4.0.74，Ndless r2023）可在 nConfig 中开启以下功能。将 `nconfig.tns` 放入 `ndless/startup` 可在开机时自动应用设置。

- **系统微调 → 我的文档增强**：显示完整文件名，支持打开、重命名和删除非 `.tns` 文件。按 Menu 或 Doc，在原菜单末尾选择搜索、属性、打开方式、新建、固定或最近文件。搜索支持名称和扩展名，新建文本或二进制文件后直接进入编辑器。
- **打开文件**：Enter 使用「Ndless 配置 → 文件关联」中的程序；未关联的 `.txt`、`.cfg` 优先用 nEdit，其他非 `.tns` 文件优先用 nHex。Ctrl+Enter 只为本次打开选择程序。
- **系统微调 → 首页快捷启动器**：从首页「设置」启动常用程序或打开最近和固定的文件。按 Menu 调整顺序、取消固定或移除条目。
- **输入法 → 个人词库**：添加拼音和短语，供系统拼音与 nEdit 共用。选中已有短语可置顶或删除。
- **输入法 → 系统拼音**：启用后，在 nEdit 选中文字，按 Ctrl+Shift+C 发送。在系统文本框的中文模式输入 `vv` 再按 Flag 预览；也可按住 Ctrl+Shift 再按 V，系统会同时切换大写锁定。按 Enter 粘贴、Esc 取消、Del 清空。停用系统拼音或重启后清空剪贴板。

## 特性

| 程序 | 下载文件 | 功能 |
| --- | --- | --- |
| nEdit | `nedit.tns` | 编辑纯文本，支持多种编码、拼音输入、选区和剪贴板 |
| nHex | `nhex.tns` | 按偏移定位，以十六进制或 ASCII 原位编辑字节 |
| nTexts | `nTexts.tns` | 阅读纯文本，支持书签、搜索、章节跳转和进度保存 |
| nSee | `nsee.tns` | 浏览、缩放和平移 JPEG、PNG、BMP 和 DIB 图片 |
| nUSB | `nusb.tns` | 在 USB 存储设备与计算器之间复制、移动文件，支持断点续传和回收站 |
| nConfig | `nconfig.tns` | 管理 Ndless 配置、启动项、系统微调和输入法 |
| nClock | `nclock.tns` | 显示常驻时钟，设置倒计时 |
| nCapture | `ncapture.tns` | 用快捷键截取系统画面 |
| nProtect | `nprotect.tns` | 为「我的文档」入口设置访问保护 |
| nHide | `nhide.tns` | 访问根目录，移动隐藏文件 |
| ThemeEditor | `themeeditor.tns` | 编辑系统配色 |
| TaskManager | `taskmanager.tns` | 查看系统任务、内存池、事件组和队列 |

nEdit 和 nHex 另提供使用 NspireIO 绘制界面的 `nedit-legacy.tns` 和 `nhex-legacy.tns`。

## 按键

长按方向键可连续移动。nEdit 和 nHex 中，轻按 Ctrl 或 Shift 对下一键生效，再按一次取消；也可以按住组合输入。字母和数字每次按下只输入一次。

| 按键 | 功能 |
| --- | --- |
| Enter / Esc | 确认 / 返回或退出 |
| Ctrl+Shift | 切换大写锁定 |
| Ctrl+O / S | 打开 / 保存文件 |
| Ctrl+G | nEdit 跳转到行，nHex 跳转到偏移 |
| Ctrl+空格 / Ctrl+× | 输入下划线 / 双引号 |
| ?! / Ctrl+Catalog | 打开标点面板 / 字符表 |
| Shift+方向键 | nEdit 扩展选区；nHex 中 Shift+上 / 下翻页 |
| Ctrl+A / C / X / V | nEdit 全选 / 复制 / 剪切 / 粘贴 |
| Ctrl+9 / 3 | nEdit 向上 / 向下翻页 |
| Del / Ctrl+Del | nEdit 删除光标前 / 后的字符，长按连续删除 |
| Flag | nEdit 切换拼音和英文输入 |
| Tab | nHex 切换十六进制和 ASCII 栏 |

nHex 的十六进制栏接受 `0–9`、`A–F`，文本栏只接受可打印 ASCII 字符（`0x20–0x7E`）。

## 构建

需要 Linux 或 WSL、Ndless SDK、GNU Make、C 编译器和 Python 3。配置好 Ndless 工具链后，在仓库根目录运行：

```sh
make test
make
```

生成的 `.tns` 文件位于各程序目录，拼音模块位于 `nEdit/pinyin/`。清理构建文件：`make clean`。

## 许可证

[GNU GPL v3.0](LICENSE)。各程序及第三方组件的许可说明见对应源码目录。
