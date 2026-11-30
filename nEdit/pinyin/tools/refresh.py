#!/usr/bin/env python3
"""Download the exact sources in data/sources.json; never used by normal builds."""

import gzip
import hashlib
import io
import json
from pathlib import Path
import urllib.request


ROOT = Path(__file__).resolve().parents[1]


def download(url, checksum):
    with urllib.request.urlopen(url, timeout=60) as response:
        data = response.read()
    if hashlib.sha256(data).hexdigest() != checksum:
        raise ValueError("download checksum mismatch: " + url)
    return data


def main():
    manifest = json.loads((ROOT / "data" / "sources.json").read_text(encoding="utf-8"))
    for entry in manifest:
        data = download(entry["url"], entry["sha256"])
        license_data = download(entry["license_url"], entry["license_sha256"])
        packed = io.BytesIO()
        with gzip.GzipFile(filename="", mode="wb", fileobj=packed,
                           mtime=0, compresslevel=9) as stream:
            stream.write(data)
        (ROOT / "data" / entry["file"]).write_bytes(packed.getvalue())
        (ROOT / entry["license"]).write_bytes(license_data)
        print(entry["file"])


if __name__ == "__main__":
    main()
