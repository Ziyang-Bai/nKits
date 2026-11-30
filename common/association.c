#include "association.h"
#include "ui.h"

#include <libndls.h>
#include <string.h>
#include <strings.h>

#define L(en, zh) ui_text(en, zh, en)

static const char *program_path;

void association_init(const char *program) {
    program_path = program;
}

void association_show(const char *extension) {
    const char *title = L("File associations", "文件关联");
    const char *name, *value;
    size_t length;
    /* Ndless uses a 15-byte key buffer: "ext.", 10 extension bytes and NUL. */
    char input[13], key[15];
    bool exists, matches;

    if (!program_path || !*program_path) {
        ui_message(title, L("Cannot determine the program filename.", "无法确定程序文件名。"));
        return;
    }
    name = strrchr(program_path, '/');
    name = name ? name + 1 : program_path;
    length = strlen(name);
    if (length >= 4 && !strcasecmp(name + length - 4, ".tns")) length -= 4;
    if (!length || strpbrk(name, " #\t\r\n")) {
        ui_message(title, L("Replace spaces and # in the program filename.",
                            "请将程序文件名中的空格和 # 改为其他字符。"));
        return;
    }
    char program[length + 1];
    memcpy(program, name, length);
    program[length] = 0;
    if (!ui_input_text(title, L("Extension (e.g. txt or bin)", "扩展名（如 txt 或 bin）"),
                       extension, input, sizeof(input))) return;
    const char *ext = input[0] == '.' ? input + 1 : input;
    if (!*ext || strlen(ext) > 10 || strpbrk(ext, ". /\\=#\t\r\n") || !strcasecmp(ext, "tns")) {
        ui_message(title, L("Use a 1-10-byte extension, e.g. txt or bin.\nNdless reserves tns for programs.",
                            "扩展名支持 1–10 字节，如 txt 或 bin。\ntns 由 Ndless 保留用于启动程序。"));
        return;
    }
    strcpy(key, "ext.");
    strcpy(key + 4, ext);
    cfg_open();
    value = cfg_get(key);
    exists = value != NULL;
    matches = value && !strcmp(value, program);
    cfg_close();
    if (exists) {
        ui_message(title, matches ?
            L("Already associated with this editor.", "此扩展名已关联到当前编辑器。") :
            L("Existing association kept.\nEdit ndless.cfg.tns to change it.",
              "原绑定已保留。\n请在 ndless.cfg.tns 修改对应的 ext. 条目。"));
        return;
    }
    cfg_register_fileext(ext, program);
    cfg_open();
    value = cfg_get(key);
    matches = value && !strcmp(value, program);
    cfg_close();
    ui_message(title, matches ?
        L("Association saved.\nOpen .ext.tns files from Documents.",
          "关联已保存。\n在文档列表打开 .ext.tns 文件即可编辑。") :
        L("Could not save association.\nCheck ndless.cfg.tns permissions.",
          "保存关联失败。\n请检查 ndless.cfg.tns 的写入权限。"));
}
