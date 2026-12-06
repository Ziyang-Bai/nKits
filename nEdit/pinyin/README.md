# nEdit 简体拼音模块

`nedit-pinyin.tns` 是 nEdit 和 nConfig 共用的独立拼音模块，内含代码、拼音词库和词频数据。将它放到**计算器文档根目录**，两个宿主即可加载同一份文件；也可放在宿主程序同目录，同目录版本优先。

打开文档后按 **Flag** 切换 English / Pinyin。主页或编辑菜单的 **Settings → Input method order** 设置顺序；打开文件时使用顺序中第一个已安装的输入法。顺序保存在 `/documents/ndless/nkits/nedit-settings.tns`，旧的同目录设置会自动迁移；目标已有设置时优先使用目标。

在 **nConfig → 系统拼音** 启用后，退出管理器即可在支持的系统原生输入框输入。按 **Flag** 切换中英文；英文模式短暂显示 **英**。候选框显示拼音及候选，查无结果时显示 **无候选字**。系统输入适配 CX II / CX II CAS OS 6.4.0.74 / Ndless r2023；nEdit 继续使用自己的编辑和输入界面。开关由 nConfig 保存；将 nConfig 部署到 `ndless/startup` 可恢复系统输入，共用模块仍放在文档根目录。

## 输入

- 输入连续拼音，例如 `nihao`、`zhongguo`、`zhongwen`；`v` 表示 `ü`。
- `'` 指定音节分隔，例如 `xi'an` 与 `xian`。
- **Space / Enter** 上屏选中的候选；**1–5** 直接选择。
- **Left / Right** 翻页，**Up / Down** 选择候选。
- **Del** 删除拼音字母；**Esc** 清空待选拼音，空闲时沿用编辑器返回操作。
- **Flag** 清空待选拼音并切换输入法。

在 **nConfig → 系统拼音 → 拼音设置** 配置简拼与模糊音，选项同时用于 nEdit 和系统输入，保存在 `/documents/ndless/nkits/nconfig.cfg`。**Enter** 切换勾选，**Tab** 保存，**Esc** 取消。

- **简拼**：支持 `nh`、`zg`、`jsj` 等声母输入，以及 `nih`、`nhao` 等全拼和声母混输。
- **模糊音**：分别开关 `z/zh`、`c/ch`、`s/sh`、`n/l`、`f/h`、`an/ang`、`en/eng`、`in/ing`，各组双向匹配。

这些选项初始关闭。全拼精确候选优先，扩展候选按词频排列。

候选按固定词频排序；连续拼音优先匹配整词，再尝试按词库分词组合。每组最多 31 个拼音字母，以 32 位音节边界掩码表示；选词后可继续输入下一组。

现代 nEdit 正文和候选框均使用系统中文字体。nEdit-Legacy 保留原像素字库的 ASCII、希腊字母和数学符号；其拼音候选框使用系统中文字体，中文正文阅读请使用 nEdit。

## 构建与数据

```sh
make -C nEdit/pinyin host-test
make -C nEdit/pinyin VERSION=dev COMMIT=local
```

构建使用 Python 3.9+ 标准库从仓库内固定快照生成词典，运行时由 `.tns` 内只读索引查询。数据取自 [pinyin-data](https://github.com/mozillazg/pinyin-data)、[phrase-pinyin-data](https://github.com/mozillazg/phrase-pinyin-data)、[jieba](https://github.com/fxsjy/jieba) 和 [OpenCC](https://github.com/BYVoid/OpenCC)。固定版本、派生规则、接口和许可证见 [NOTICES](NOTICES) 与 `LICENSE.*`。Actions 和 Release 同时提供模块及包含这些通知的 `nedit-notices.zip`。
