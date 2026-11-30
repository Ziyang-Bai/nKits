#!/usr/bin/env python3
"""Build the read-only pinyin dictionary from the vendored source files."""

import argparse
from collections import defaultdict
import gzip
import hashlib
import json
from pathlib import Path
import re
import tempfile
import unicodedata


ROOT = Path(__file__).resolve().parents[1]


def read_sources():
    sources = {}
    manifest = json.loads((ROOT / "data" / "sources.json").read_text(encoding="utf-8"))
    for entry in manifest:
        path = ROOT / "data" / entry["file"]
        data = gzip.decompress(path.read_bytes())
        if hashlib.sha256(data).hexdigest() != entry["sha256"]:
            raise ValueError("source checksum mismatch: " + str(path))
        sources[entry["file"]] = data.decode("utf-8").splitlines()
    return sources


def records(lines):
    for line in lines:
        line = line.split("#", 1)[0].strip()
        if line:
            yield line


def spelling(reading):
    reading = unicodedata.normalize("NFD", reading.lower().replace("u:", "v"))
    reading = reading.replace("u\u0308", "v")
    reading = "".join(c for c in reading if unicodedata.category(c) != "Mn")
    parts = re.split(r"[\s'\u2019]+", reading.strip())
    if not parts or any(not re.fullmatch("[a-z]+", part) for part in parts):
        return None
    key = "".join(parts)
    if len(key) > 31:
        return None
    boundaries = 0
    pos = 0
    for part in parts[:-1]:
        pos += len(part)
        boundaries |= 1 << (pos - 1)
    return key, boundaries


def dictionary(sources):
    traditional = set()
    for line in records(sources["TSCharacters.txt.gz"]):
        char, targets = line.split("\t", 1)
        # Identity alternatives are shared characters, not traditional-only forms.
        if char not in targets.split():
            traditional.add(char)

    chars = {}
    for line in records(sources["pinyin.txt.gz"]):
        code, readings = line.split(":", 1)
        char = chr(int(code.removeprefix("U+"), 16))
        if not "\u4e00" <= char <= "\u9fff" or char in traditional:
            continue
        try:
            char.encode("gb2312")
        except UnicodeEncodeError:
            continue
        chars[char] = readings.split(",")

    def eligible(text):
        return 1 <= len(text) <= 10 and all(char in chars for char in text)

    frequencies = {}
    for line in sources["jieba-dict.txt.gz"]:
        text, freq, _ = line.split()
        if eligible(text):
            frequencies[text] = max(frequencies.get(text, 0), int(freq))

    words = defaultdict(set)

    def add(text, reading):
        result = spelling(reading)
        if result is not None:
            key, boundaries = result
            words[key].add((text, boundaries))

    for char, readings in chars.items():
        for reading in readings:
            add(char, reading)
    for line in records(sources["large_pinyin.txt.gz"]):
        text, reading = line.split(":", 1)
        if frequencies.get(text, 0) > 0:
            add(text, reading)

    return words, frequencies


def emit(stream, words, frequencies):
    strings = bytearray()
    offsets = {}

    def intern(text):
        if text not in offsets:
            offsets[text] = len(strings)
            strings.extend(text.encode("utf-8"))
            strings.append(0)
        return offsets[text]

    keys = []
    candidates = []
    for key in sorted(words):
        key_offset = intern(key)
        first = len(candidates)
        ranked = sorted(words[key], key=lambda word: (
            -frequencies.get(word[0], 0), word[0].encode("utf-8"), word[1]))
        for text, boundaries in ranked:
            candidates.append((intern(text), boundaries))
        keys.append((key_offset, first, len(ranked)))

    if max(len(strings), len(candidates), len(keys)) > 0xffffffff:
        raise ValueError("dictionary exceeds 32-bit offsets")
    stream.write("/* Pinyin sources, filtering and licenses: ../NOTICES. */\n")
    stream.write("static const char pinyin_strings[] =\n")
    for pos in range(0, len(strings), 24):
        escaped = "".join("\\%03o" % byte for byte in strings[pos:pos + 24])
        stream.write('    "' + escaped + '"\n')
    stream.write(";\n\nstatic const PinyinWord pinyin_words[] = {\n")
    for text, boundaries in candidates:
        stream.write("    {%du, 0x%xu},\n" % (text, boundaries))
    stream.write("};\n\nstatic const PinyinKey pinyin_keys[] = {\n")
    for key, first, count in keys:
        stream.write("    {%du, %du, %du},\n" % (key, first, count))
    stream.write("};\n")
    return len(keys), len(candidates), len(strings)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    words, frequencies = dictionary(read_sources())
    args.output.parent.mkdir(parents=True, exist_ok=True)
    tmp = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", encoding="ascii", newline="\n",
                                         dir=args.output.parent, delete=False) as stream:
            tmp = Path(stream.name)
            keys, candidates, size = emit(stream, words, frequencies)
        tmp.replace(args.output)
    finally:
        if tmp is not None:
            tmp.unlink(missing_ok=True)
    table_size = size + 1 + keys * 12 + candidates * 8
    print("%d keys, %d candidates, %d string bytes, %d table bytes" %
          (keys, candidates, size, table_size))


if __name__ == "__main__":
    main()
