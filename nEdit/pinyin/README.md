# nEdit 简体拼音模块

将 `nedit-pinyin.tns` 放到计算器上 `nedit.tns` 所在的同一文件夹。模块内含代码、拼音词库和词频数据，nEdit 按需加载；卸载时删除该模块即可。

打开文档后按 **Flag** 切换 English / Pinyin。主页或编辑菜单的 **Settings → Input method order** 设置顺序；打开文件时使用顺序中第一个已安装的输入法。顺序保存在同目录的 `nedit-settings.tns`。

## 输入

- 输入连续拼音，例如 `nihao`、`zhongguo`、`zhongwen`；`v` 表示 `ü`。
- `'` 指定音节分隔，例如 `xi'an` 与 `xian`。
- **Space / Enter** 上屏选中的候选；**1–5** 直接选择。
- **Left / Right** 翻页，**Up / Down** 选择候选。
- **Del** 删除拼音字母；**Esc** 清空待选拼音，空闲时沿用编辑器返回操作。
- **Flag** 清空待选拼音并切换输入法。

候选按固定词频排序；连续拼音优先匹配整词，再尝试按词库分词组合。每组最多 31 个拼音字母，以 32 位音节边界掩码表示；选词后可继续输入下一组。

现代 nEdit 正文和候选框均使用系统中文字体。nEdit-Legacy 保留原像素字库的 ASCII、希腊字母和数学符号；其拼音候选框使用系统中文字体，中文正文阅读请使用 nEdit。

## 构建与数据

```sh
make -C nEdit/pinyin host-test
make -C nEdit/pinyin VERSION=dev COMMIT=local
```

构建使用 Python 3.9+ 标准库从仓库内固定快照生成词典，运行时由 `.tns` 内只读索引查询。数据取自 [pinyin-data](https://github.com/mozillazg/pinyin-data)、[phrase-pinyin-data](https://github.com/mozillazg/phrase-pinyin-data)、[jieba](https://github.com/fxsjy/jieba) 和 [OpenCC](https://github.com/BYVoid/OpenCC)。固定版本、派生规则、接口和许可证见 [NOTICES](NOTICES) 与 `LICENSE.*`。Actions 和 Release 同时提供模块及包含这些通知的 `nedit-notices.zip`。
