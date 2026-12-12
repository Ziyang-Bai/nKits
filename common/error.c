#include "error.h"
#include "language.h"

#include <stdio.h>
#include <string.h>

static const ErrorText messages[] = {
    {"file path is empty or too long", "文件路径为空或过长", "le chemin est vide ou trop long"},
    {"cannot open file: ", "无法打开文件：", "impossible d’ouvrir le fichier : "},
    {"file already exists", "文件已存在", "le fichier existe déjà"},
    {"cannot create file: ", "无法创建文件：", "impossible de créer le fichier : "},
    {"created file flush/close failed: ", "新文件刷新或关闭失败：", "échec de vidage/fermeture du nouveau fichier : "},
    {"path is too long for backup", "备份路径过长", "chemin de sauvegarde trop long"},
    {"save and restore failed; backup kept at ", "保存与恢复均失败，备份保留在：", "échec d’enregistrement et de restauration ; sauvegarde conservée : "},
    {"path is too long for temporary file", "临时文件路径过长", "chemin temporaire trop long"},
    {"cannot create temporary file: ", "无法创建临时文件：", "impossible de créer le fichier temporaire : "},
    {"saved path is too long", "保存路径过长", "chemin enregistré trop long"},
    {"source open failed: ", "无法打开源文件：", "échec d’ouverture de la source : "},
    {"destination open failed: ", "无法打开目标文件：", "échec d’ouverture de la destination : "},
    {"write failed: ", "写入失败：", "échec d’écriture : "},
    {"read failed: ", "读取失败：", "échec de lecture : "},
    {"flush failed: ", "刷新失败：", "échec de vidage : "},
    {"close failed: ", "关闭失败：", "échec de fermeture : "},
    {"source close failed: ", "关闭源文件失败：", "échec de fermeture de la source : "},
};

static const ErrorText *match_error(const char *error, const ErrorText *table, size_t count, size_t *length) {
    for (size_t i = 0; i < count; ++i) {
        *length = strlen(table[i].english);
        if (!strncmp(error, table[i].english, *length)) return &table[i];
    }
    return NULL;
}

const char *error_translate(const char *error, const ErrorText *local, size_t message_count,
                            const ErrorText *operations, size_t operation_count,
                            char *text, size_t capacity) {
    UiLanguage language = ui_language();
    if (language == UI_ENGLISH) return error;
    const char *body = error, *operation = "";
    for (unsigned pass = 0; pass < 2; ++pass) {
        size_t length;
        /* The common "read failed: " must precede nHex's local "read failed". */
        const ErrorText *message = match_error(body, messages, sizeof(messages) / sizeof(messages[0]), &length);
        if (!message) message = match_error(body, local, message_count, &length);
        if (message) {
            char *restored;
            snprintf(text, capacity, "%s%s%s", operation,
                     language == UI_FRENCH ? message->french : message->chinese, body + length);
            restored = operation[0] ? strstr(text, "; original restored") : NULL;
            if (restored) snprintf(restored, capacity - (size_t)(restored - text),
                                   "%s", language == UI_FRENCH ?
                                   " ; fichier d’origine restauré" : "；原文件已恢复");
            return text;
        }
        for (size_t i = 0; i < operation_count; ++i) {
            size_t length = strlen(operations[i].english);
            if (!strncmp(error, operations[i].english, length)) {
                body = error + length;
                operation = language == UI_FRENCH ? operations[i].french : operations[i].chinese;
                break;
            }
        }
    }
    return error;
}
