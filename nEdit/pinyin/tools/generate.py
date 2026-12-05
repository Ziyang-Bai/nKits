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

    texts = sorted({text for entries in words.values() for text, _ in entries},
                   key=lambda text: (-frequencies.get(text, 0), text.encode("utf-8")))
    ranks = {text: rank for rank, text in enumerate(texts)}
    text_offsets = [intern(text) for text in texts]
    keys = []
    candidates = []
    trie = ({}, set())
    syllables = set()
    for key in sorted(words):
        key_offset = intern(key)
        first = len(candidates)
        ranked = sorted(words[key], key=lambda word: (ranks[word[0]], word[1]))
        for text, boundaries in ranked:
            candidates.append((ranks[text], boundaries))
            node = trie
            start = 0
            for end in range(1, len(key) + 1):
                if end != len(key) and not boundaries & (1 << (end - 1)):
                    continue
                syllable = key[start:end]
                syllables.add(syllable)
                if syllable not in node[0]:
                    node[0][syllable] = ({}, set())
                node = node[0][syllable]
                start = end
            node[1].add(ranks[text])
        keys.append((key_offset, first, len(ranked)))

    syllables = sorted(syllables)
    if len(syllables) > 0xffff:
        raise ValueError("dictionary exceeds 16-bit syllable IDs")
    syllable_ids = {syllable: i for i, syllable in enumerate(syllables)}
    syllable_offsets = [intern(syllable) for syllable in syllables]
    pending = [(0, trie)]
    nodes = []
    terminals = []
    for syllable, (children, entries) in pending:
        first_child = len(pending)
        for label, child in sorted(children.items()):
            pending.append((syllable_ids[label], child))
        nodes.append((first_child, len(terminals), syllable, len(children)))
        terminals.extend(sorted(entries))
    # The sentinel supplies the final node's terminal range.
    nodes.append((0, len(terminals), 0, 0))

    if max(len(strings), len(candidates), len(keys), len(nodes), len(terminals)) > 0xffffffff:
        raise ValueError("dictionary exceeds 32-bit offsets")
    stream.write("/* Pinyin sources, filtering and licenses: ../NOTICES. */\n")
    stream.write("static const char pinyin_strings[] =\n")
    for pos in range(0, len(strings), 24):
        escaped = "".join("\\%03o" % byte for byte in strings[pos:pos + 24])
        stream.write('    "' + escaped + '"\n')
    stream.write(";\n\nstatic const PinyinWord pinyin_words[] = {\n")
    for rank, boundaries in candidates:
        stream.write("    {%du, 0x%xu},\n" % (rank, boundaries))
    stream.write("};\n\nstatic const PinyinKey pinyin_keys[] = {\n")
    for key, first, count in keys:
        stream.write("    {%du, %du, %du},\n" % (key, first, count))
    stream.write("};\n\nstatic const PinyinNode pinyin_nodes[] = {\n")
    for child, word, syllable, count in nodes:
        stream.write("    {%du, %du, %du, %du},\n" % (child, word, syllable, count))
    stream.write("};\n")
    for name, values in (("texts", text_offsets), ("syllables", syllable_offsets),
                         ("node_words", terminals)):
        stream.write("\nstatic const uint32_t pinyin_%s[] = {\n" % name)
        for pos in range(0, len(values), 12):
            stream.write("    " + ", ".join("%du" % value for value in values[pos:pos + 12]) + ",\n")
        stream.write("};\n")
    table_size = (len(strings) + 1 + len(keys) * 12 + len(candidates) * 8 +
                  len(nodes) * 12 + (len(texts) + len(syllables) + len(terminals)) * 4)
    return len(keys), len(candidates), len(strings), table_size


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
            keys, candidates, size, table_size = emit(stream, words, frequencies)
        tmp.replace(args.output)
    finally:
        if tmp is not None:
            tmp.unlink(missing_ok=True)
    print("%d keys, %d candidates, %d string bytes, %d table bytes" %
          (keys, candidates, size, table_size))


if __name__ == "__main__":
    main()
