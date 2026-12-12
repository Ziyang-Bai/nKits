#include "error.h"
#include "language.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    return 1; \
} } while (0)

static UiLanguage language = UI_CHINESE;

UiLanguage ui_language(void) {
    return language;
}

static const ErrorText messages[] = {
    {"backup already exists: ", "备份已存在：", "la sauvegarde existe déjà : "},
    {"backup already exists; recover or remove ", "备份已存在，请先恢复或删除：", "la sauvegarde existe déjà ; restaurer ou supprimer : "},
    {"read failed", "读取失败", "échec de lecture"},
    {"journal seek failed: ", "定位日志失败：", "échec de positionnement du journal : "},
    {"seek failed: ", "定位失败：", "échec de positionnement : "},
};
static const ErrorText operations[] = {
    {"backup ", "备份：", "sauvegarde : "},
    {"install ", "安装新文件：", "installation : "},
    {"restore ", "恢复原文件：", "restauration : "},
    {"journal ", "日志：", "journal : "},
    {"source ", "源文件：", "source : "},
    {"temporary file ", "临时文件：", "fichier temporaire : "},
};

static const char *translate(const char *error, char *text, size_t capacity) {
    return error_translate(error, messages, sizeof(messages) / sizeof(messages[0]),
                           operations, sizeof(operations) / sizeof(operations[0]), text, capacity);
}

int main(void) {
    static const struct { const char *error, *text; } cases[] = {
        {"cannot open file: errno 2 /documents/a.tns", "无法打开文件：errno 2 /documents/a.tns"},
        {"file path is empty or too long", "文件路径为空或过长"},
        {"file already exists", "文件已存在"},
        {"cannot create file: errno 13", "无法创建文件：errno 13"},
        {"created file flush/close failed: errno 5", "新文件刷新或关闭失败：errno 5"},
        {"path is too long for backup", "备份路径过长"},
        {"backup already exists: /documents/a.nedit.backup", "备份已存在：/documents/a.nedit.backup"},
        {"backup already exists; recover or remove a.nhex.backup", "备份已存在，请先恢复或删除：a.nhex.backup"},
        {"save and restore failed; backup kept at a.backup", "保存与恢复均失败，备份保留在：a.backup"},
        {"path is too long for temporary file", "临时文件路径过长"},
        {"cannot create temporary file: errno 13", "无法创建临时文件：errno 13"},
        {"saved path is too long", "保存路径过长"},
        {"source open failed: errno 2", "无法打开源文件：errno 2"},
        {"destination open failed: errno 13", "无法打开目标文件：errno 13"},
        {"write failed: errno 5", "写入失败：errno 5"},
        {"read failed: errno 5", "读取失败：errno 5"},
        {"read failed", "读取失败"},
        {"read failed unexpectedly", "读取失败 unexpectedly"},
        {"flush failed: errno 5", "刷新失败：errno 5"},
        {"close failed: errno 5", "关闭失败：errno 5"},
        {"source close failed: errno 5; original restored", "关闭源文件失败：errno 5; original restored"},
        {"journal seek failed: errno 5", "定位日志失败：errno 5"},
        {"journal read failed", "日志：读取失败"},
        {"temporary file read failed: errno 5", "临时文件：读取失败：errno 5"},
        {"backup source open failed: errno 2", "备份：无法打开源文件：errno 2"},
        {"restore destination open failed: errno 13", "恢复原文件：无法打开目标文件：errno 13"},
        {"install write failed: disk; original restored", "安装新文件：写入失败：disk；原文件已恢复"},
        {"install write failed: disk; original restored trailing", "安装新文件：写入失败：disk；原文件已恢复"},
        {"write failed: disk; original restored", "写入失败：disk; original restored"},
        {"restore close failed: disk; original restored", "恢复原文件：关闭失败：disk；原文件已恢复"},
    };
    char text[768], other[768], expected[768];
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        CHECK(translate(cases[i].error, text, sizeof(text)) == text);
        CHECK(!strcmp(text, cases[i].text));
    }
    {
        static const char *const unknown[] = {
            "", "unrecognized errno 5", "backup unrecognized errno 5; original restored",
            "install restore write failed: disk", "read faile"
        };
        for (size_t i = 0; i < sizeof(unknown) / sizeof(unknown[0]); ++i) {
            strcpy(text, "unchanged");
            CHECK(translate(unknown[i], text, sizeof(text)) == unknown[i]);
            CHECK(!strcmp(text, "unchanged"));
        }
    }
    for (size_t capacity = 1; capacity <= strlen(cases[0].text) + 1; ++capacity) {
        memset(text, '#', sizeof(text));
        snprintf(expected, capacity, "%s", cases[0].text);
        CHECK(translate(cases[0].error, text, capacity) == text);
        CHECK(!strcmp(text, expected));
        CHECK(text[capacity] == '#');
    }
    {
        const char *error = "install write failed: disk; original restored";
        CHECK(translate(error, text, 56) == text);
        CHECK(!strcmp(text, "安装新文件：写入失败：disk; original restore"));
        snprintf(expected, sizeof(expected), "%s", "安装新文件：写入失败：disk；原文件已恢复");
        expected[56] = '\0';
        CHECK(translate(error, text, 57) == text);
        CHECK(!strcmp(text, expected));
    }
    CHECK(translate("read failed: first", text, sizeof(text)) == text);
    CHECK(translate("cannot open file: second", other, sizeof(other)) == other);
    CHECK(!strcmp(text, "读取失败：first"));
    CHECK(!strcmp(other, "无法打开文件：second"));
    language = UI_ENGLISH;
    CHECK(translate(cases[0].error, text, sizeof(text)) == cases[0].error);
    language = UI_FRENCH;
    CHECK(!strcmp(translate("cannot open file: errno 2 /documents/a.tns", text, sizeof(text)),
                  "impossible d’ouvrir le fichier : errno 2 /documents/a.tns"));
    CHECK(!strcmp(translate("backup already exists: /documents/a", text, sizeof(text)),
                  "la sauvegarde existe déjà : /documents/a"));
    CHECK(!strcmp(translate("install write failed: disk; original restored", text, sizeof(text)),
                  "installation : échec d’écriture : disk ; fichier d’origine restauré"));
    CHECK(!strcmp(translate("journal read failed", text, sizeof(text)), "journal : échec de lecture"));
    puts("error translation tests passed");
    return 0;
}
