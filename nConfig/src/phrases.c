#include "phrases.h"
#include "ime.h"
#include "ui.h"
#include "common/browser.h"
#include "common/config_path.h"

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

static void save_error(const char *title, const char *error) {
    if (!strcmp(error, "Personal phrases saved; live reload failed"))
        ui_message(title, L("Saved. Re-enable system Pinyin to reload the vocabulary.",
            "已保存。请重新启用系统拼音以载入词库。",
            "Enregistré. Réactivez le pinyin système pour recharger le vocabulaire."));
    else ui_message(L("Could not save vocabulary", "词库保存失败", "Échec de l’enregistrement"), error);
}

static bool load_phrases(PinyinPhrases *list, const char *title) {
    if (pinyin_phrases_load(list, get_documents_dir())) return true;
    ui_message(title, L("Cannot read ndless/nkits/phrases.cfg. Check the file before editing.",
        "无法读取 ndless/nkits/phrases.cfg，请检查词库文件。",
        "Lecture de ndless/nkits/phrases.cfg impossible. Vérifiez le fichier."));
    return false;
}

static int choose_phrase(UiCanvas *canvas, const char *title, const PinyinPhrases *list,
                         const char *first, const char *second, unsigned selected) {
    const char *items[PINYIN_PHRASE_LIMIT + 2] = {first, second};
    char (*rows)[sizeof(PinyinPhrase) + 1] = list->count ? malloc(list->count * sizeof(*rows)) : NULL;
    if (list->count && !rows) {
        nconfig_error("Out of memory");
        return -1;
    }
    for (unsigned i = 0; i < list->count; ++i) {
        snprintf(rows[i], sizeof(*rows), "%s  %s", list->items[i].key, list->items[i].text);
        items[i + 2] = rows[i];
    }
    int choice = ui_menu(canvas, title, items, list->count + 2, selected);
    free(rows);
    return choice;
}

void phrases_menu(void) {
    static unsigned selected;
    const char *title = L("Personal phrases", "个人词库", "Expressions personnelles");
    const char *actions[] = {L("Pin to top", "置顶", "Épingler en tête"), L("Delete", "删除", "Supprimer")};
    const char *items[] = {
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
    if (load_phrases(list, title)) for (;;) {
        int choice = choose_phrase(&canvas, title, list, items[0], items[1], selected);
        if (choice < 0) break;
        selected = (unsigned)choice;
        int action = choice < 2 ? -1 : ui_menu(&canvas, list->items[choice - 2].text, actions, 2, 0);
        if (choice < 2) {
            if (!add_phrase(list, items[choice], choice == 1)) continue;
            selected = 2;
        } else if (!action) {
            pinyin_phrase_add(list, list->items[choice - 2]);
            selected = 2;
        } else if (action == 1) {
            if (!nconfig_confirm(L("Delete phrase?", "删除短语？", "Supprimer l’expression ?"),
                    list->items[choice - 2].text, actions[1])) continue;
            pinyin_phrase_remove(list, choice - 2);
            if (selected >= list->count + 2) --selected;
        } else continue;
        const char *error;
        if (!ime_save_phrases(list, &error)) {
            save_error(title, error);
            break;
        }
    }
    ui_canvas_close(&canvas);
    free(list);
}

static void import_phrases(PinyinPhrases *list, const char *title) {
    char path[FILENAME_MAX];
    if (!nconfig_pick_file(path) || !load_phrases(list, title)) return;
    unsigned before = list->count;
    if (!pinyin_phrases_import(list, path)) {
        ui_message(title, L("Cannot import. Use UTF-8: pinyin, Tab, phrase, one per line. Limit: 128 phrases in total.",
            "无法导入。请使用 UTF-8，每行“拼音、制表符、短语”，合计最多 128 条。",
            "Import impossible. UTF-8 : pinyin, tabulation, expression, une par ligne. Limite : 128 au total."));
        return;
    }
    if (before == list->count) {
        ui_message(title, L("No new phrases.", "没有新短语。", "Aucune nouvelle expression."));
        return;
    }
    char message[160];
    snprintf(message, sizeof(message), L("Add %u phrases? Existing phrases stay first.",
        "添加 %u 条短语？已有短语的优先级保持不变。", "Ajouter %u expressions après celles déjà présentes ?"),
        list->count - before);
    if (!nconfig_confirm(title, message, L("Import", "导入", "Importer"))) return;
    const char *error;
    if (!ime_save_phrases(list, &error)) save_error(title, error);
}

static void export_phrases(const PinyinPhrases *list, const char *name) {
    char path[FILENAME_MAX];
    const char *title = L("Export UTF-8 vocabulary", "导出 UTF-8 词库", "Exporter le vocabulaire UTF-8");
    if (!list->count) {
        ui_message(title, L("Nothing to export.", "没有可导出的词条。", "Rien à exporter."));
        return;
    }
    if (!browser_join_path(path, sizeof(path), config_documents(get_documents_dir()), name)) {
        nconfig_error("path is too long");
        return;
    }
    if (!nconfig_confirm(L("Export (replace if present)?", "导出（覆盖同名文件）？", "Exporter et remplacer si présent ?"),
                         path, L("Export", "导出", "Exporter"))) return;
    const char *error;
    if (!ime_export_phrases(list, path, &error)) nconfig_error(error);
    else {
        refresh_docbrowser(0x1B5A);
        ui_message(title, path);
    }
}

static void learned_menu(UiCanvas *canvas, PinyinPhrases *list, const char *title) {
    PinyinLearning *learning = pinyin_learning;
    pinyin_learning_load(learning, get_documents_dir(), false);
    if (!learning->path[0]) {
        ui_message(title, L("Cannot read pinyin.learn.", "无法读取 pinyin.learn。", "Lecture de pinyin.learn impossible."));
        return;
    }
    list->count = 0;
    for (unsigned i = 0; i < learning->count; ++i)
        pinyin_phrase_add(list, learning->items[i].phrase);
    unsigned selected = 0;
    while (list->count) {
        const char *clear = L("Clear learned words", "清空已学词条", "Effacer les mots appris");
        int choice = choose_phrase(canvas, title, list,
            L("Export as phrases", "导出为短语", "Exporter comme expressions"), clear, selected);
        if (choice < 0) return;
        selected = (unsigned)choice;
        if (!choice) {
            export_phrases(list, "pinyin-learned.txt.tns");
            continue;
        }
        if (choice == 1) {
            if (!nconfig_confirm(clear, L("Forget all learned words? Personal phrases are kept.",
                    "清空全部已学词条？个人短语将保留。", "Oublier tous les mots appris ? Les expressions personnelles restent."),
                    L("Clear", "清空", "Effacer"))) continue;
            list->count = learning->count = 0;
        } else {
            const PinyinPhrase *phrase = &list->items[choice - 2];
            if (!nconfig_confirm(L("Forget this word?", "忘记此词？", "Oublier ce mot ?"), phrase->text,
                                 L("Forget", "忘记", "Oublier"))) continue;
            for (unsigned i = learning->count; i; --i) {
                const PinyinPhrase *word = &learning->items[i - 1].phrase;
                if (!strcmp(word->key, phrase->key) && !strcmp(word->text, phrase->text))
                    pinyin_forget(learning, i - 1);
            }
            pinyin_phrase_remove(list, choice - 2);
        }
        const char *error;
        if (!ime_save_learning(learning, &error)) {
            save_error(title, error);
            return;
        }
    }
    ui_message(title, L("No learned words.", "没有已学词条。", "Aucun mot appris."));
}

void vocabulary_page(UiCanvas *canvas) {
    const char *title = L("Vocabulary", "词库管理", "Vocabulaire");
    const char *items[] = {
        L("Prediction and typography", "中文联想与排版优化", "Prédiction et typographie"),
        L("Import personal phrases", "导入个人短语", "Importer des expressions"),
        L("Export personal phrases", "导出个人短语", "Exporter les expressions"),
        L("Learned words", "已学词条", "Mots appris")
    };
    unsigned selected = 0;
    for (;;) {
        int choice = ui_menu(canvas, title, items, sizeof(items) / sizeof(*items), selected);
        if (choice < 0) return;
        selected = (unsigned)choice;
        if (!choice) {
            PinyinOptions options = *ime_options();
            int predict = options.prediction, format = options.typography;
            UiField fields[] = {
                {.label = L("Next word suggestions", "中文联想", "Prédire le mot suivant"),
                 .type = UI_FIELD_CHECK, .value = &predict},
                {.label = L("Chinese spacing and punctuation", "中文排版优化（空格与标点）", "Espaces et ponctuation en chinois"),
                 .type = UI_FIELD_CHECK, .value = &format}
            };
            if (!ui_form(items[choice], fields, 2)) continue;
            options.prediction = predict != 0;
            options.typography = format != 0;
            const char *error;
            if (!ime_set_options(options, &error)) nconfig_error(error);
            continue;
        }
        PinyinPhrases *list = malloc(sizeof(*list));
        if (!list) { nconfig_error("Out of memory"); return; }
        if (choice == 1) import_phrases(list, items[choice]);
        else if (choice == 3) learned_menu(canvas, list, items[choice]);
        else if (load_phrases(list, items[choice])) export_phrases(list, "pinyin-phrases.txt.tns");
        free(list);
    }
}
