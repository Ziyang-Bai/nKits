#!/usr/bin/env python3
"""Regenerate gb18030.inc from the pinned indexes stored beside this file.

GB18030 uses a reversible 2005 profile, not WHATWG's asymmetric 2022 mapping.
GBK uses Microsoft's original CP936 mapping independently. Run with Python 3;
no downloads or external modules are used.
"""

from hashlib import sha256
from pathlib import Path

REVISION = "7d2e3e08e11f57ba1b080390b490d53648c6f69c"
SOURCE_URL = "https://raw.githubusercontent.com/whatwg/encoding/" + REVISION + "/"
SOURCES = {
    "index-gb18030.txt":
        "746b3c55f1a8ec4b90b451f384437a17fd37cd51cd668456a28071a758d10784",
    "index-gb18030-ranges.txt":
        "874c6b6f6f74cf7d427ad228d5b41ddd9354fffd92a2259bf429f86e6baa7a1e",
    "CP936.TXT":
        "b86f601c575e9ab457380b6f7abef03c75499cc6075bdc8b4b27f3f2de74bf6a",
}


def read_index(path, base=10):
    data = path.read_bytes()
    if sha256(data).hexdigest() != SOURCES[path.name]:
        raise ValueError("SHA256 mismatch: " + str(path))
    rows = []
    for line in data.decode("utf-8").splitlines():
        fields = line.split("#", 1)[0].split()
        if len(fields) >= 2:
            rows.append((int(fields[0], base), int(fields[1], 16)))
    return rows


def reverse_index(table):
    # Ascending pointers make setdefault retain the lowest pointer per scalar.
    pointers = {}
    for pointer, codepoint in enumerate(table):
        if codepoint:
            pointers.setdefault(codepoint, pointer)
    return [pointers[codepoint] for codepoint in sorted(pointers)]


def main():
    root = Path(__file__).resolve().parent
    table = [0] * 23940
    for pointer, codepoint in read_index(root / "index-gb18030.txt"):
        table[pointer] = codepoint
    ranges = read_index(root / "index-gb18030-ranges.txt")

    # Restore the 2005 PUA mappings replaced by WHATWG's 2022 two-byte index.
    # A3 A0 is also restored from WHATWG's duplicate U+3000 to U+E5E5 so that
    # every Unicode scalar can roundtrip. Keep A8 BC -> U+1E3F (2005).
    # The raw source files stay unchanged and their SHA256 values stay pinned.
    restore = (
        (0xA3A0, 0xE5E5),
        (0xA6D9, 0xE78D), (0xA6DA, 0xE78E), (0xA6DB, 0xE78F),
        (0xA6DC, 0xE790), (0xA6DD, 0xE791), (0xA6DE, 0xE792),
        (0xA6DF, 0xE793), (0xA6EC, 0xE794), (0xA6ED, 0xE795),
        (0xA6F3, 0xE796), (0xFE59, 0xE81E), (0xFE61, 0xE826),
        (0xFE66, 0xE82B), (0xFE67, 0xE82C), (0xFE6D, 0xE832),
        (0xFE7E, 0xE843), (0xFE90, 0xE854), (0xFEA0, 0xE864),
    )
    for pair, codepoint in restore:
        lead, trail = pair >> 8, pair & 0xFF
        offset = 0x40 if trail < 0x7F else 0x41
        table[(lead - 0x81) * 190 + trail - offset] = codepoint

    reverse = reverse_index(table)

    gbk_table = [0] * 23940
    for pair, codepoint in read_index(root / "CP936.TXT", 16):
        if pair > 0xFF:
            lead, trail = pair >> 8, pair & 0xFF
            offset = 0x40 if trail < 0x7F else 0x41
            gbk_table[(lead - 0x81) * 190 + trail - offset] = codepoint
    gbk_reverse = reverse_index(gbk_table)

    lines = [
        "/* Reversible GB18030-2005 profile; see encoding/generate.py.",
        " * WHATWG encoding source revision: " + REVISION,
        " * " + SOURCE_URL,
        " * Restore 19 PUA mappings; keep the original four-byte ranges.",
        " * Range pointer 7457 <-> U+E7C7 is handled by the codec.",
        " */",
        "static const uint16_t gb18030_table[23940] = {",
    ]
    for start in range(0, len(table), 12):
        lines.append("    " + ", ".join(f"0x{value:04x}" for value in
                                       table[start:start + 12]) + ",")
    lines += ["};", "", "static const uint16_t gb18030_reverse[] = {"]
    for start in range(0, len(reverse), 12):
        lines.append("    " + ", ".join(str(pointer) for pointer in
                                       reverse[start:start + 12]) + ",")
    lines += [
        "};",
        "",
        "#define GB18030_REVERSE_COUNT \\",
        "    (sizeof(gb18030_reverse) / sizeof(gb18030_reverse[0]))",
        "",
        "static const struct {",
        "    uint32_t pointer;",
        "    uint32_t codepoint;",
        "} gb18030_ranges[] = {",
    ]
    for pointer, codepoint in ranges:
        lines.append(f"    {{{pointer}u, 0x{codepoint:04x}u}},")
    lines += [
        "};",
        "",
        "#define GB18030_RANGE_COUNT \\",
        "    (sizeof(gb18030_ranges) / sizeof(gb18030_ranges[0]))",
        "",
    ]
    lines += [
        "/* Microsoft CP936.TXT table version 2.01, dated 1/7/2000.",
        " * https://www.unicode.org/Public/MAPPINGS/VENDORS/MICSFT/WINDOWS/CP936.TXT",
        " */",
        "static const uint16_t gbk_table[23940] = {",
    ]
    for start in range(0, len(gbk_table), 12):
        lines.append("    " + ", ".join(f"0x{value:04x}" for value in
                                       gbk_table[start:start + 12]) + ",")
    lines += ["};", "", "static const uint16_t gbk_reverse[] = {"]
    for start in range(0, len(gbk_reverse), 12):
        lines.append("    " + ", ".join(str(pointer) for pointer in
                                       gbk_reverse[start:start + 12]) + ",")
    lines += [
        "};",
        "",
        "#define GBK_REVERSE_COUNT \\",
        "    (sizeof(gbk_reverse) / sizeof(gbk_reverse[0]))",
        "",
    ]
    (root / "gb18030.inc").write_bytes("\n".join(lines).encode("ascii"))
    print(f"gb18030_table: {len(table)}, gb18030_reverse: {len(reverse)}, "
          f"gb18030_ranges: {len(ranges)}")
    print(f"gbk_table: {len(gbk_table)}, gbk_reverse: {len(gbk_reverse)}")


if __name__ == "__main__":
    main()
