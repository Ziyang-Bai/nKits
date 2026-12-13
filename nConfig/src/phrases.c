#include "phrases.h"
#include "ime.h"
#include "common/ui.h"

#include <libndls.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define L(en, zh, fr) ui_text(en, zh, fr)

static bool add_phrase(PinyinPhrases *list, const char *title, bool selection) {
    PinyinPhrase draft = {0};
    if (selection && !ime_selection(draft.text, sizeof(draft.text))) {
        ui_message(title, L("Enable system Pinyin. Send a short selection (up to 93 UTF-8 bytes) from nEdit with Ctrl+Shift+C.",
            "请启用系统拼音，在 nEdit 中用 Ctrl+Shift+C 发送选区（最多 93 个 UTF-8 字节）。",
            "Activez le pinyin système. Dans nEdit, envoyez la sélection (93 octets UTF-8 max.) avec Ctrl+Maj+C."));
        return false;
    }
    UiField fields[] = {
        {.label = L("Pinyin (1-31 letters)", "拼音（1 至 31 个字母）", "Pinyin (1 à 31 lettres)"),
         .type = UI_FIELD_TEXT, .text = draft.key, .capacity = sizeof(draft.key)},
        {.label = L("Phrase (93 UTF-8 bytes max.)", "短语（最多 93 个 UTF-8 字节）", "Expression (93 octets UTF-8 max.)"),
         .type = UI_FIELD_TEXT, .text = draft.text, .capacity = sizeof(draft.text)}
    };
    while (ui_form(title, fields, 2)) {
        if (pinyin_phrase_add(list, draft)) return true;
        ui_message(title, L("Use letters A-Z and a nonempty single line. Limit: 128 phrases.",
            "请输入英文字母及非空的单行短语，词库最多保存 128 条。",
            "Utilisez les lettres A-Z et une ligne non vide. Limite : 128 expressions."));
    }
    return false;
}

void phrases_menu(void) {
    static unsigned selected;
    const char *title = L("Personal phrases", "个人词库", "Expressions personnelles");
    const char *actions[] = {L("Pin to top", "置顶", "Épingler en tête"), L("Delete", "删除", "Supprimer")};
    const char *items[PINYIN_PHRASE_LIMIT + 2] = {
        L("Add phrase", "新增短语", "Ajouter une expression"),
        L("Add nEdit selection", "添加 nEdit 选区", "Ajouter la sélection nEdit")
    };
    UiCanvas canvas;
    PinyinPhrases *list = malloc(sizeof(*list));
    if (!list || !ui_canvas_open(&canvas)) {
        free(list);
        ui_message(title, L("Not enough memory.", "内存不足。", "Mémoire insuffisante."));
        return;
    }
    if (!pinyin_phrases_load(list, get_documents_dir())) {
        ui_message(title, L("Cannot read ndless/nkits/phrases.cfg. Check the file before editing.",
            "无法读取 ndless/nkits/phrases.cfg，请检查词库文件。",
            "Lecture de ndless/nkits/phrases.cfg impossible. Vérifiez le fichier."));
    } else for (;;) {
        char (*rows)[sizeof(PinyinPhrase) + 1] = list->count ? malloc(list->count * sizeof(*rows)) : NULL;
        if (list->count && !rows) {
            ui_message(title, L("Not enough memory.", "内存不足。", "Mémoire insuffisante."));
            break;
        }
        for (unsigned i = 0; i < list->count; ++i) {
            snprintf(rows[i], sizeof(*rows), "%s  %s", list->items[i].key, list->items[i].text);
            items[i + 2] = rows[i];
        }
        int choice = ui_menu(&canvas, title, items, list->count + 2, selected);
        if (choice < 0) {
            free(rows);
            break;
        }
        selected = (unsigned)choice;
        int action = choice < 2 ? -1 : ui_menu(&canvas, items[choice], actions, 2, 0);
        free(rows);
        if (choice < 2) {
            if (!add_phrase(list, items[choice], choice == 1)) continue;
            selected = 2;
        } else if (!action) {
            pinyin_phrase_add(list, list->items[choice - 2]);
            selected = 2;
        } else if (action == 1) {
            int confirm = ui_confirm(L("Delete phrase?", "删除短语？", "Supprimer l’expression ?"),
                list->items[choice - 2].text, actions[1], L("Cancel", "取消", "Annuler"));
            wait_no_key_pressed();
            if (confirm != 1) continue;
            pinyin_phrase_remove(list, choice - 2);
            if (selected >= list->count + 2) --selected;
        } else continue;
        const char *error;
        if (!ime_save_phrases(list, &error)) {
            if (!strcmp(error, "Personal phrases saved; live reload failed"))
                ui_message(title, L("Saved. Re-enable system Pinyin to reload the phrases.",
                    "已保存。请重新启用系统拼音以载入词库。",
                    "Enregistré. Réactivez le pinyin système pour recharger les expressions."));
            else ui_message(L("Could not save phrases", "词库保存失败", "Échec de l’enregistrement"), error);
            break;
        }
    }
    ui_canvas_close(&canvas);
    free(list);
}
