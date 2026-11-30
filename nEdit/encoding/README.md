# nEdit 中文编码表

## 来源与版本

GB18030 数据固定取自 WHATWG Encoding Standard 提交
[`7d2e3e08e11f57ba1b080390b490d53648c6f69c`](https://encoding.spec.whatwg.org/commit-snapshots/7d2e3e08e11f57ba1b080390b490d53648c6f69c/)
（快照更新于 2026-11-20），不随在线标准自动更新：

- [`index-gb18030.txt`](https://raw.githubusercontent.com/whatwg/encoding/7d2e3e08e11f57ba1b080390b490d53648c6f69c/index-gb18030.txt)：双字节映射。
- [`index-gb18030-ranges.txt`](https://raw.githubusercontent.com/whatwg/encoding/7d2e3e08e11f57ba1b080390b490d53648c6f69c/index-gb18030-ranges.txt)：207 个四字节区间起点。

两个原始文件均原样保留，头部日期均为 2024-09-18；`generate.py` 固定其 SHA-256。
原始文本格式见标准的 [Indexes](https://encoding.spec.whatwg.org/commit-snapshots/7d2e3e08e11f57ba1b080390b490d53648c6f69c/#indexes)：
忽略空行及 `#` 注释，前两列以 TAB 分隔，分别为十进制 pointer 和十六进制 Unicode 码点；后续列不参与转换。

GBK 独立采用 Unicode 归档的 Microsoft
[`CP936.TXT`](https://www.unicode.org/Public/MAPPINGS/VENDORS/MICSFT/WINDOWS/CP936.TXT)，
表版本 **2.01**、Unicode 版本 **2.0**、原始日期 **1/7/2000**。
文件原样保留，SHA-256 同样固定在生成器中；前两列分别为十六进制 CP936 编码和 Unicode 码点，
`#` 后为说明，空映射或未列出的编码视为未定义。
这是固定历史映射，而非对现代 Windows 所有行为的承诺；Unicode 的
[归档说明](https://www.unicode.org/Public/MAPPINGS/ReadMe.txt) 也指出这些表不再更新，且不保证与任何平台的现行行为完全一致。

## 编辑器采用的映射

nEdit 采用 **GB18030-2005 兼容的可逆映射**，不是 WHATWG 网页兼容映射，也不声明符合 GB18030-2022。
这样可使全部 1,112,064 个 Unicode 标量值（U+0000–U+10FFFF，不含 U+D800–U+DFFF）经 GB18030 编解码往返不变，包括私用区、未分配码点及非字符。
转换失败时严格报错，不插入 U+FFFD、`?` 或 HTML 数字字符引用；截断序列、非法字节和 GBK 无法表示的字符同样失败。

WHATWG 的双字节索引采用 2022 映射，但将 `A3 A0` 额外映射到 U+3000，导致 U+E5E5 无法编码；
其编码器另将 18 个旧私用区码点映射到新字符的双字节位置，造成不对称转换。
见 [gb18030 encoder](https://encoding.spec.whatwg.org/commit-snapshots/7d2e3e08e11f57ba1b080390b490d53648c6f69c/#gb18030-encoder)。
nEdit 在生成表时恢复 `A3 A0 ↔ U+E5E5`，并恢复下列 2005 双字节映射；右列字符仍由原四字节区间表示：

| 字节 | nEdit / 2005 | WHATWG / 2022 |
| --- | --- | --- |
| A6 D9 | U+E78D | U+FE10 |
| A6 DA | U+E78E | U+FE12 |
| A6 DB | U+E78F | U+FE11 |
| A6 DC | U+E790 | U+FE13 |
| A6 DD | U+E791 | U+FE14 |
| A6 DE | U+E792 | U+FE15 |
| A6 DF | U+E793 | U+FE16 |
| A6 EC | U+E794 | U+FE17 |
| A6 ED | U+E795 | U+FE18 |
| A6 F3 | U+E796 | U+FE19 |
| FE 59 | U+E81E | U+9FB4 |
| FE 61 | U+E826 | U+9FB5 |
| FE 66 | U+E82B | U+9FB6 |
| FE 67 | U+E82C | U+9FB7 |
| FE 6D | U+E832 | U+9FB8 |
| FE 7E | U+E843 | U+9FB9 |
| FE 90 | U+E854 | U+9FBA |
| FE A0 | U+E864 | U+9FBB |

2005 与 2022 的这 18 对映射交换见 Unicode 提交文件
[L2/22-274R，附录 A](https://www.unicode.org/L2/L2022/22274r-disruptive-changes.pdf)；
2005 的 `A8 BC ↔ U+1E3F` 修订见
[L2/06-394](https://www.unicode.org/L2/L2006/06394-gb18030-2005.txt)。
保留该修订及四字节 pointer `7457 ↔ U+E7C7`，而不是恢复为 2000 版本。

GBK 使用上述独立 CP936 表，不复用 GB18030 双字节表。`80 ↔ U+20AC`；
只接受有定义的单、双字节序列，不接受或输出四字节序列，未定义的双字节位置严格失败。
它不是 WHATWG 网页 GBK：WHATWG 的 [GBK decoder](https://encoding.spec.whatwg.org/commit-snapshots/7d2e3e08e11f57ba1b080390b490d53648c6f69c/#gbk-decoder)
实际与 GB18030 解码器共用。GB18030 的 U+20AC 则编码为 `A2 E3`。
字符往返不等于原字节往返：合法别名（例如单字节 `80`）保存后可能变为规范编码。

## 区间与生成格式

双字节 pointer 为 `(b1 - 0x81) * 190 + b2 - offset`，其中 `b1` 为 `81–FE`，
`b2` 为 `40–7E` 或 `80–FE`，`offset` 分别为 `40` 或 `41`。
四字节格式为 `81–FE 30–39 81–FE 30–39`，pointer 为：

```text
(((b1 - 0x81) * 10 + b2 - 0x30) * 126 + b3 - 0x81) * 10 + b4 - 0x30
```

按 [GB18030 range algorithms](https://encoding.spec.whatwg.org/commit-snapshots/7d2e3e08e11f57ba1b080390b490d53648c6f69c/#index-gb18030-ranges-code-point)，
取不大于 pointer 的最后一个区间起点 `(p, u)`，得到 `u + pointer - p`；编码使用码点方向的同一查找，且先查双字节表。
特殊值 `7457` 必须单独处理。有效 pointer 为 `0–39419` 或 `189000–1237575`；其余失败。
最后一区间从 `(189000, U+10000)` 到 U+10FFFF，补充平面无需逐字符大表。
四字节区间与 ASCII、双字节表共同覆盖全部 Unicode 标量值，不能仅用区间表编码所有字符。

在仓库根目录重新生成：

```sh
python nEdit/encoding/generate.py
```

仅需 Python 3 标准库；从本地固定源文件生成 `gb18030.inc`，运行时无需 Python、网络或系统编码库。
该文件包含按 pointer 排列的 `uint16_t gb18030_table[23940]`（0 表示未映射）、
按 `(codepoint, pointer)` 排序且每个码点仅保留最小 pointer 的 `uint16_t gb18030_reverse[]`，
以及使用 `uint32_t` 字段的 `{ pointer, codepoint }` 区间起点数组 `gb18030_ranges[]`。
`GB18030_REVERSE_COUNT` 和 `GB18030_RANGE_COUNT` 由数组大小计算。
独立的 `uint16_t gbk_table[23940]` 和 `uint16_t gbk_reverse[]` 使用相同的 pointer 布局及反向排序规则，
`GBK_REVERSE_COUNT` 由数组大小计算；未定义表项为 0，ASCII 单独处理。

## 许可证

Copyright © WHATWG (Apple, Google, Mozilla, Microsoft).

[`LICENSE`](LICENSE) 原样保留该提交的
[上游完整许可证](https://raw.githubusercontent.com/whatwg/encoding/7d2e3e08e11f57ba1b080390b490d53648c6f69c/LICENSE)：
原始标准及索引适用 CC BY 4.0，纳入源代码的部分适用 BSD 3-Clause。
`gb18030.inc` 的 GB18030 部分是经上述 19 处双字节映射修订、重排后的派生表，并非原始索引副本。
分发源码及二进制时应按 BSD 条款保留 WHATWG 版权、条款和免责声明。

[`LICENSE-UNICODE`](LICENSE-UNICODE) 原样保留
[Unicode License V3](https://www.unicode.org/license.txt)（Copyright © 1991-2026 Unicode, Inc.），
适用于 `CP936.TXT` 及由它重排生成的 GBK 表。Unicode 的
[Terms of Use](https://www.unicode.org/copyright.html) 第 2、3 节明确将 `/Public/` 下的数据文件纳入此许可；
[MAPPINGS 目录](https://www.unicode.org/Public/MAPPINGS/) 亦链接这些条款。
分发这些数据或派生表时，应随副本或随附文档保留 Unicode 版权及完整许可通知。
本目录的第三方许可证不替代项目其他代码的许可证。
