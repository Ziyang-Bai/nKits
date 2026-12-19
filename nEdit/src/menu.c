#include "ui.h"
#include "menu.h"
#include "settings.h"
#include "common/association.h"
#include "common/browser_ui.h"
#include "common/editor_symbols.h"
#include "common/input_symbols.h"

#ifdef NEDIT_LEGACY
#define UI_PROGRAM "nEdit-Legacy"
#else
#define UI_PROGRAM "nEdit"
#endif
#include "information.h"

#define L(en, zh, fr) ui_text(en, zh, fr)
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

char *ui_prompt(const char *title, const char *label, const char *initial) {
    char *value = malloc(NEDIT_PATH_MAX);
    if (!value) return NULL;
    if (!ui_input_text(title, label, initial ? initial : "", value, NEDIT_PATH_MAX)) {
        free(value);
        return NULL;
    }
    return value;
}

int ui_confirm_save(Ui *ui) {
    if (!ui || !ui->initialized) return 3;
    const char *items[] = {
        L("Save", "保存", "Enregistrer"),
        L("Discard changes", "放弃更改", "Abandonner les modifications"),
        L("Cancel", "取消", "Annuler")
    };
    int choice = ui_menu(&editor_canvas, L("Save changes?", "保存更改？", "Enregistrer les modifications ?"), items, COUNT(items), 0);
    return choice < 0 ? 3 : choice + 1;
}

char *ui_choose_file(Ui *ui, const char *initial_path, bool *create, bool home) {
    const char *cancel = L("Cancel", "取消", "Annuler");
    const char *open = L("Open file", "打开文件", "Ouvrir un fichier");
    const char *items[] = {
        L("Browse files", "浏览文件", "Parcourir les fichiers"),
        L("Enter path", "输入路径", "Saisir un chemin"),
        L("Create file", "新建文件", "Créer un fichier"),
        L("Help", "帮助", "Aide"),
        L("About " UI_PROGRAM, "关于 " UI_PROGRAM, "À propos de " UI_PROGRAM),
        L("Settings", "设置", "Réglages"),
        L("File associations", "文件关联", "Associations de fichiers"),
        L("Exit " UI_PROGRAM, "退出 " UI_PROGRAM, "Quitter " UI_PROGRAM)
    };
    unsigned selected = 0;
    if (create) *create = false;
    if (!ui || !ui->initialized) return NULL;
    if (!home) items[3] = cancel;
    for (;;) {
        int choice = ui_menu(&editor_canvas, home ? UI_PROGRAM : open, items, home ? COUNT(items) : 4, selected);
        if (choice < 0 || (!home && choice == 3)) return NULL;
        selected = (unsigned)choice;
        char *path = NULL;
        if (choice == 0) path = browser_choose_file(&editor_canvas, initial_path, NEDIT_PATH_MAX);
        else if (choice == 1) {
            path = ui_prompt(open, L("File path", "文件路径", "Chemin du fichier"),
                             initial_path && initial_path[0] ? initial_path : get_documents_dir());
        } else if (choice == 2) {
            char suggested[NEDIT_PATH_MAX];
            snprintf(suggested, sizeof(suggested), "%s/new.txt", get_documents_dir());
            path = ui_prompt(items[2], L("New file path", "新文件路径", "Chemin du nouveau fichier"), suggested);
            if (path && create) *create = true;
        } else if (choice == 3 || choice == 4) show_information(ui, choice == 4);
        else if (choice == 5) settings_show();
        else if (choice == 6) association_show("txt");
        else return NULL;
        if (path) return path;
    }
}

int ui_clipboard_menu(const char *title, const char *const *items, unsigned count, unsigned selected) {
    return ui_menu(&editor_canvas, title, items, count, selected);
}

InputAction ui_show_menu(Ui *ui) {
    enum { SAVE, FILES, EDIT, GO, ENCODING, SETTINGS, HELP, ABOUT, CLOSE };
    const char *items[] = {
        L("Save   Ctrl+S", "保存　Ctrl+S", "Enregistrer   Ctrl+S"),
        L("File...", "文件…", "Fichier…"),
        L("Edit...", "编辑…", "Édition…"),
        L("Go to...", "跳转…", "Atteindre…"),
        L("Encoding...", "编码…", "Encodage…"),
        L("Settings", "设置", "Réglages"),
        L("Help", "帮助", "Aide"),
        L("About", "关于", "À propos"),
        L("Close file   Esc", "关闭文件　Esc", "Fermer le fichier   Esc")
    };
    typedef struct { const char *label; InputAction action; } Action;
    const Action files[] = {
        {L("Open   Ctrl+O", "打开　Ctrl+O", "Ouvrir   Ctrl+O"), INPUT_OPEN},
        {L("New   Ctrl+N", "新建　Ctrl+N", "Nouveau   Ctrl+N"), INPUT_NEW},
        {L("Save As and return home", "另存为并返回主页", "Enregistrer sous et accueil"), INPUT_SAVE_AS},
        {L("Reload   Ctrl+R", "重新载入　Ctrl+R", "Recharger   Ctrl+R"), INPUT_RELOAD},
        {L("File associations", "文件关联", "Associations de fichiers"), INPUT_NONE},
    };
    const Action edit[] = {
        {L("Insert symbol   Catalog", "插入符号　Catalog", "Insérer un symbole   Catalog"), INPUT_SYMBOLS},
        {L("Select all   Ctrl+A", "全选　Ctrl+A", "Tout sélectionner   Ctrl+A"), INPUT_SELECT_ALL},
        {L("Copy   Ctrl+C", "复制　Ctrl+C", "Copier   Ctrl+C"), INPUT_COPY},
        {L("Cut   Ctrl+X", "剪切　Ctrl+X", "Couper   Ctrl+X"), INPUT_CUT},
        {L("Paste   Ctrl+V", "粘贴　Ctrl+V", "Coller   Ctrl+V"), INPUT_PASTE},
        {L("Delete next   Ctrl+Del", "删除后一个字　Ctrl+Del", "Effacer après   Ctrl+Suppr"), INPUT_DELETE},
        {L("Send selection   Ctrl+Shift+C", "发送选区　Ctrl+Shift+C", "Envoyer la sélection   Ctrl+Maj+C"), INPUT_SEND},
        {L("Clipboard history   Ctrl+Shift+V", "剪贴板历史　Ctrl+Shift+V", "Historique   Ctrl+Maj+V"), INPUT_HISTORY},
    };
    const Action go[] = {
        {L("Go to line   Ctrl+G", "跳转到行　Ctrl+G", "Aller à la ligne   Ctrl+G"), INPUT_GOTO},
        {L("Document start   Ctrl+Up", "文首　Ctrl+上", "Début du document   Ctrl+Haut"), INPUT_DOCUMENT_HOME},
        {L("Document end   Ctrl+Down", "文尾　Ctrl+下", "Fin du document   Ctrl+Bas"), INPUT_DOCUMENT_END},
    };
    const Action encoding[] = {
        {L("Reopen with encoding", "按编码重新打开", "Rouvrir avec un encodage"), INPUT_REOPEN_ENCODING},
        {L("Convert and save", "转换编码并保存", "Convertir et enregistrer"), INPUT_SAVE_ENCODING},
    };
    const struct { const Action *items; unsigned count; } groups[] = {
        [FILES] = {files, COUNT(files)}, [EDIT] = {edit, COUNT(edit)},
        [GO] = {go, COUNT(go)}, [ENCODING] = {encoding, COUNT(encoding)}
    };
    static unsigned selected, row[ENCODING + 1];
    if (!ui || !ui->initialized) return INPUT_NONE;
    for (;;) {
        int choice = ui_menu(&editor_canvas, UI_PROGRAM, items, COUNT(items), selected);
        if (choice < 0) return INPUT_NONE;
        selected = (unsigned)choice;
        if (choice == SAVE) return INPUT_SAVE;
        if (choice == CLOSE) return INPUT_EXIT;
        if (choice == SETTINGS) return INPUT_SETTINGS;
        if (choice == HELP || choice == ABOUT) {
            show_information(ui, choice == ABOUT);
            continue;
        }
        const Action *group = groups[selected].items;
        unsigned count = groups[selected].count;
        const char *labels[count];
        for (unsigned i = 0; i < count; ++i) labels[i] = group[i].label;
        for (;;) {
            int index = ui_menu(&editor_canvas, items[selected], labels, count, row[selected]);
            if (index < 0) break;
            row[selected] = (unsigned)index;
            InputAction action = group[index].action;
            if (action != INPUT_NONE) return action;
            association_show("txt");
        }
    }
}

typedef struct {
    uint32_t value;
    const char *name;
    const char *chinese, *french;
} Symbol;

static const Symbol symbols[] = {
    {0x03b1, "alpha", "alpha", "alpha"}, {0x03b2, "beta", "beta", "beta"}, {0x03b3, "gamma", "gamma", "gamma"},
    {0x03b4, "delta", "delta", "delta"}, {0x03b5, "epsilon", "epsilon", "epsilon"}, {0x03b6, "zeta", "zeta", "zeta"},
    {0x03b7, "eta", "eta", "eta"}, {0x03b8, "theta", "theta", "theta"}, {0x03b9, "iota", "iota", "iota"},
    {0x03ba, "kappa", "kappa", "kappa"}, {0x03bb, "lambda", "lambda", "lambda"}, {0x03bc, "mu", "mu", "mu"},
    {0x03bd, "nu", "nu", "nu"}, {0x03be, "xi", "xi", "xi"}, {0x03bf, "omicron", "omicron", "omicron"},
    {0x03c0, "pi", "pi", "pi"}, {0x03c1, "rho", "rho", "rho"}, {0x03c3, "sigma", "sigma", "sigma"},
    {0x03c4, "tau", "tau", "tau"}, {0x03c5, "upsilon", "upsilon", "upsilon"}, {0x03c6, "phi", "phi", "phi"},
    {0x03c7, "chi", "chi", "chi"}, {0x03c8, "psi", "psi", "psi"}, {0x03c9, "omega", "omega", "omega"},
    {0x0393, "Gamma", "Gamma", "Gamma"}, {0x0394, "Delta", "Delta", "Delta"}, {0x0398, "Theta", "Theta", "Theta"},
    {0x039b, "Lambda", "Lambda", "Lambda"}, {0x039e, "Xi", "Xi", "Xi"}, {0x03a0, "Pi", "Pi", "Pi"},
    {0x03a3, "Sigma", "Sigma", "Sigma"}, {0x03a6, "Phi", "Phi", "Phi"}, {0x03a8, "Psi", "Psi", "Psi"},
    {0x03a9, "Omega", "Omega", "Omega"}, {0x00b0, "degree", "度", "degré"}, {0x00b1, "plus/minus", "正负号", "plus/moins"},
    {0x00b2, "squared", "平方", "carré"}, {0x00b3, "cubed", "立方", "cube"}, {0x00d7, "multiply", "乘号", "multiplication"},
    {0x00f7, "divide", "除号", "division"}, {0x221a, "square root", "平方根", "racine carrée"}, {0x221e, "infinity", "无穷", "infini"},
    {0x2264, "less/equal", "小于等于", "inférieur ou égal"}, {0x2265, "greater/equal", "大于等于", "supérieur ou égal"}, {0x2260, "not equal", "不等于", "différent"},
    {0x2248, "approximate", "约等于", "environ"}, {0x222b, "integral", "积分", "intégrale"}, {0x2202, "partial", "偏导数", "dérivée partielle"},
    {0x2207, "nabla", "梯度", "nabla"}, {0x2211, "sum", "求和", "somme"}, {0x220f, "product", "连乘", "produit"},
    {0x2190, "left arrow", "左箭头", "flèche gauche"}, {0x2192, "right arrow", "右箭头", "flèche droite"}, {0x21d2, "implies", "蕴含", "implique"},
    {0x00b7, "middle dot", "中点", "point médian"},
#ifdef NEDIT_LEGACY
    {0x2148, "imaginary unit", "虚数单位", "unité imaginaire"}, {0x212f, "Euler's number", "自然常数", "nombre d'Euler"},
    {0x02b3, "radians", "弧度", "radians"}, {0x1d4d, "gradians", "百分度", "grades"}
#endif
};

uint32_t ui_choose_symbol(Ui *ui) {
    static const char punctuation[] = "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
    const unsigned punctuation_count = sizeof(punctuation) - 1;
    const unsigned count = punctuation_count + sizeof(symbols) / sizeof(symbols[0]);
    KeyRepeat repeat = {0};
    const UiTheme *theme = &ui_themes[0];
    unsigned selected = 0;
    if (!ui || !ui->initialized) return 0;
    for (;;) {
        unsigned index, start = selected / 24 * 24;
        SymbolStep step;
        char label[80];
        uint32_t value = selected < punctuation_count ? pinyin_width(punctuation[selected], ui->full_width) :
                         symbols[selected - punctuation_count].value;
        ui_canvas_begin(&editor_canvas);
        snprintf(label, sizeof(label), L("Symbols  %u/%u", "符号　%u/%u", "Symboles  %u/%u"), selected / 24 + 1, (count + 23) / 24);
        ui_draw_header(editor_canvas.gc, theme, label);
        for (index = start; index < start + 24 && index < count; ++index) {
            int x = 10 + (index - start) % 6 * 51;
            int y = 34 + (index - start) / 6 * 36;
            int bg = index == selected ? theme->highlight_bg : theme->bg;
            int fg = index == selected ? theme->highlight_fg : theme->fg;
            uint32_t code = index < punctuation_count ? pinyin_width(punctuation[index], ui->full_width) :
                            symbols[index - punctuation_count].value;
            uint16_t text[2] = {editor_glyph(code), 0};
            ui_fill(editor_canvas.gc, x, y, 44, 28, bg);
            ui_draw_u16(editor_canvas.gc, text, x + 16, y + 5, Regular11, fg);
        }
        snprintf(label, sizeof(label), "U+%04lX  %s", (unsigned long)value,
                 selected < punctuation_count ? L("Punctuation", "标点", "Ponctuation") :
                 L(symbols[selected - punctuation_count].name, symbols[selected - punctuation_count].chinese, symbols[selected - punctuation_count].french));
        ui_draw_row_text(editor_canvas.gc, label, 8, 188, 304, Regular9, theme->fg);
        ui_draw_footer(editor_canvas.gc, theme, L("Tab page   Enter insert   Esc cancel", "Tab 翻页　Enter 插入　Esc 取消", "Tab page   Entrée insérer   Esc retour"));
        ui_canvas_end(&editor_canvas);
        lcd_blit(ui_canvas_pixels(&editor_canvas), SCR_320x240_565);
        step = editor_symbol_step(&repeat, &selected, count, 6, start + 24);
        if (step != SYMBOL_MOVE) {
            return step == SYMBOL_ACCEPT ? value : 0;
        }
    }
}
