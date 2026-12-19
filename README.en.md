# nKits

[简体中文](README.md) | **English**

[![Build](https://github.com/Ziyang-Bai/nKits/actions/workflows/build.yml/badge.svg)](https://github.com/Ziyang-Bai/nKits/actions/workflows/build.yml)

Native tools for the TI-Nspire CX and CX II, built with the Ndless SDK.

## Getting started

Install Ndless on your handheld. Download the `.tns` files you need from [Releases](https://github.com/Ziyang-Bai/nKits/releases), transfer them to the handheld, and open them in **My Documents**.

- To read or edit a text file, name it `example.txt.tns` and open it with nTexts or nEdit.
- To use Pinyin, place `nedit-pinyin.tns` at the root of **My Documents**. nEdit and nConfig share this module. In nEdit, press Flag to switch between Chinese and English.

## Tools

| Program | Download | What it does |
| --- | --- | --- |
| nEdit | `nedit.tns` | Edit plain text with support for multiple encodings, Pinyin input, selections, and the clipboard. |
| nHex | `nhex.tns` | Jump to an offset and edit bytes in place as hexadecimal values or ASCII characters. |
| nTexts | `nTexts.tns` | Read plain text, set bookmarks, search, jump to chapters, and save your reading position. |
| nSee | `nsee.tns` | View, zoom, and pan JPEG, PNG, BMP, and DIB images. |
| nUSB | `nusb.tns` | Copy or move files between USB storage and the handheld, resume transfers, and use the recycle bin. |
| nConfig | `nconfig.tns` | Customize system behavior and input methods, view startup times and resident modules. |
| nClock | `nclock.tns` | Display a persistent clock and set a countdown timer. |
| nCapture | `ncapture.tns` | Take a screenshot with a keyboard shortcut. |
| nProtect | `nprotect.tns` | Restrict access to My Documents. |
| nHide | `nhide.tns` | Browse the root directory and move hidden files. |
| ThemeEditor | `themeeditor.tns` | Edit system colors. |
| TaskManager | `taskmanager.tns` | Inspect system tasks, memory pools, event groups, and queues. |

nEdit and nHex also provide legacy versions with NspireIO interfaces: `nedit-legacy.tns` and `nhex-legacy.tns`.

## Building

You need Linux or WSL, the Ndless SDK, GNU Make, a C compiler, and Python 3. Once the Ndless toolchain is set up, run these commands from the repository root:

```sh
make test
make
```

Each program's directory contains its built `.tns` files. The Pinyin module is in `nEdit/pinyin/`. Run `make clean` to remove build artifacts.

## License

[GNU GPL v3.0](LICENSE). See the respective source directories for individual program and third-party license notices.
