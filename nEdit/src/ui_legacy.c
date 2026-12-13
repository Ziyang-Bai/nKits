#include "ui.h"
#include "settings.h"
#include "ime_ui.h"
#include "common/ui.h"
#include "common/association.h"
#include "common/browser_ui.h"
#include "common/editor_keys.h"
#include "common/editor_symbols.h"

#include <libndls.h>
#include <nspireio/nspireio.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UI_PROGRAM "nEdit-Legacy"
#include "information.h"

#define L(en, zh, fr) ui_text(en, zh, fr)

#define TEXT_X 36
#define BODY_Y 32
#define BODY_ROW_HEIGHT 10
#define VISIBLE_COLUMNS ((SCREEN_WIDTH - TEXT_X) / NIO_CHAR_WIDTH)

/* NspireIO's RGB565 buffer is private; capture its lcd_blit presentation. */
static UiCanvas composition_canvas;
static const ImeView *frame_composition;
static const char *frame_title, *frame_status, *frame_footer, *frame_encoding;

void __real_lcd_blit(void *buffer, scr_type_t buffer_type);

void __wrap_lcd_blit(void *buffer, scr_type_t buffer_type) {
    if ((!frame_composition && !frame_title) || buffer_type != SCR_320x240_565) {
        __real_lcd_blit(buffer, buffer_type);
        return;
    }
    ui_canvas_begin(&composition_canvas);
    memcpy(ui_canvas_pixels(&composition_canvas), buffer,
           SCREEN_WIDTH * SCREEN_HEIGHT * sizeof(uint16_t));
    if (frame_title) {
        Gc gc = composition_canvas.gc;
        const UiTheme *theme = &ui_themes[0];
        ui_fill(gc, 0, 0, SCREEN_WIDTH, 27, theme->bg);
        ui_fill(gc, 0, 212, SCREEN_WIDTH, 28, theme->bg);
        ui_draw_text_clipped(gc, frame_title, 2, 0, 316, Regular9, theme->fg);
        ui_draw_text_clipped(gc, frame_status, 2, 13, 316, Regular9, theme->muted);
        if (!frame_composition) {
            ui_draw_text_clipped(gc, frame_footer, 2, 212, 316, Regular9, theme->muted);
            ui_draw_text_clipped(gc, frame_encoding, 2, 225, 316, Regular9, theme->muted);
        }
    }
    if (frame_composition) {
        ime_ui_draw(composition_canvas.gc, frame_composition);
        if (frame_title)
            ui_draw_text_clipped(composition_canvas.gc, L("Flag next  1-5 choose  Esc clear", "Flag 换页　1-5 选择　Esc 清除", "Flag suivant  1-5 choisir  Esc effacer"),
                                 2, 220, 316, Regular9, ui_themes[0].muted);
    }
    ui_canvas_end(&composition_canvas);
    __real_lcd_blit(ui_canvas_pixels(&composition_canvas), SCR_320x240_565);
}

static void draw_text(int x, int y, const char *text, int background, int foreground) {
    nio_vram_pixel_puts(x, y, text, background, foreground);
}

typedef struct {
    uint32_t value;
    const char *name, *chinese, *french;
    uint8_t rows[7];
} Symbol;

static const Symbol symbols[] = {
    {0x03b1, "alpha", "alpha", "alpha",   {0,0,13,18,18,18,13}},
    {0x03b2, "beta", "beta", "beta",    {12,18,18,28,18,18,28}},
    {0x03b3, "gamma", "gamma", "gamma",   {0,0,17,17,10,4,4}},
    {0x03b4, "delta", "delta", "delta",   {6,8,4,14,17,17,14}},
    {0x03b5, "epsilon", "epsilon", "epsilon", {0,0,14,16,12,16,14}},
    {0x03b6, "zeta", "zeta", "zeta",    {31,2,4,8,16,14,2}},
    {0x03b7, "eta", "eta", "eta",     {0,0,22,25,17,1,1}},
    {0x03b8, "theta", "theta", "theta",   {14,17,17,31,17,17,14}},
    {0x03b9, "iota", "iota", "iota",    {0,4,0,4,4,4,6}},
    {0x03ba, "kappa", "kappa", "kappa",   {0,0,18,20,24,20,18}},
    {0x03bb, "lambda", "lambda", "lambda",  {16,8,8,12,10,18,17}},
    {0x03bc, "mu", "mu", "mu",      {0,0,18,18,18,29,16}},
    {0x03bd, "nu", "nu", "nu",      {0,0,17,17,18,20,8}},
    {0x03be, "xi", "xi", "xi",      {14,16,14,8,14,1,14}},
    {0x03bf, "omicron", "omicron", "omicron", {0,0,14,17,17,17,14}},
    {0x03c0, "pi", "pi", "pi",      {0,0,31,10,10,10,11}},
    {0x03c1, "rho", "rho", "rho",     {0,14,17,17,30,16,16}},
    {0x03c3, "sigma", "sigma", "sigma",   {0,0,15,18,17,17,14}},
    {0x03c4, "tau", "tau", "tau",     {0,0,31,4,4,4,3}},
    {0x03c5, "upsilon", "upsilon", "upsilon", {0,0,17,17,17,17,14}},
    {0x03c6, "phi", "phi", "phi",     {4,4,14,21,21,14,4}},
    {0x03c7, "chi", "chi", "chi",     {0,17,10,4,10,17,0}},
    {0x03c8, "psi", "psi", "psi",     {4,21,21,21,14,4,4}},
    {0x03c9, "omega", "omega", "omega",   {0,0,17,17,21,21,10}},
    {0x0393, "Gamma", "Gamma", "Gamma",   {31,16,16,16,16,16,16}},
    {0x0394, "Delta", "Delta", "Delta",   {4,4,10,10,17,17,31}},
    {0x0398, "Theta", "Theta", "Theta",   {14,17,17,21,17,17,14}},
    {0x039b, "Lambda", "Lambda", "Lambda",  {4,4,10,10,17,17,17}},
    {0x039e, "Xi", "Xi", "Xi",      {31,0,0,14,0,0,31}},
    {0x03a0, "Pi", "Pi", "Pi",      {31,17,17,17,17,17,17}},
    {0x03a3, "Sigma", "Sigma", "Sigma",   {31,16,8,4,8,16,31}},
    {0x03a6, "Phi", "Phi", "Phi",     {4,14,21,21,21,14,4}},
    {0x03a8, "Psi", "Psi", "Psi",     {21,21,21,14,4,4,4}},
    {0x03a9, "Omega", "Omega", "Omega",   {14,17,17,17,10,10,27}},
    {0x00b0, "degree", "度", "degré",  {6,9,9,6,0,0,0}},
    {0x00b1, "plus/minus", "正负号", "plus/moins", {0,4,4,31,4,0,31}},
    {0x00b2, "squared", "平方", "carré", {12,2,4,8,14,0,0}},
    {0x00b3, "cubed", "立方", "cube",   {12,2,4,2,12,0,0}},
    {0x00d7, "multiply", "乘号", "multiplication",{0,17,10,4,10,17,0}},
    {0x00f7, "divide", "除号", "division",  {0,4,0,31,0,4,0}},
    {0x221a, "square root", "平方根", "racine carrée", {0,7,4,4,20,12,4}},
    {0x221e, "infinity", "无穷", "infini",{0,0,10,21,21,10,0}},
    {0x2264, "less/equal", "小于等于", "inférieur ou égal", {2,4,8,16,8,4,31}},
    {0x2265, "greater/equal", "大于等于", "supérieur ou égal", {8,4,2,1,2,4,31}},
    {0x2260, "not equal", "不等于", "différent", {0,2,31,4,31,8,0}},
    {0x2248, "approximate", "约等于", "environ", {0,9,22,0,9,22,0}},
    {0x222b, "integral", "积分", "intégrale",{6,8,8,8,8,8,16}},
    {0x2202, "partial", "偏导数", "dérivée partielle", {12,2,1,15,17,17,14}},
    {0x2207, "nabla", "梯度", "nabla",   {31,17,17,10,10,4,4}},
    {0x2211, "sum", "求和", "somme",     {31,16,8,4,8,16,31}},
    {0x220f, "product", "连乘", "produit", {31,10,10,10,10,10,10}},
    {0x2190, "left arrow", "左箭头", "flèche gauche", {0,4,8,31,8,4,0}},
    {0x2192, "right arrow", "右箭头", "flèche droite", {0,4,2,31,2,4,0}},
    {0x21d2, "implies", "蕴含", "implique", {0,4,2,31,2,31,4}},
    {0x00b7, "middle dot", "中点", "point médian", {0,0,0,4,0,0,0}},
    {0x2148, "imaginary unit", "虚数单位", "unité imaginaire", {2,0,6,4,4,8,12}},
    {0x212f, "Euler's number", "自然常数", "nombre d'Euler", {0,0,14,17,30,16,14}},
    {0x02b3, "radians", "弧度", "radians", {20,24,16,16,0,0,0}},
    {0x1d4d, "gradians", "百分度", "grades", {12,20,12,4,24,0,0}}
};

static void draw_character(int x, int y, uint32_t value, int bg, int fg) {
    size_t index;
    char text[2] = {'?', '\0'};
    if (value >= 0x20 && value <= 0x7e) {
        text[0] = (char)value;
    } else if (value == '\t') {
        text[0] = ' ';
    } else {
        for (index = 0; index < sizeof(symbols) / sizeof(symbols[0]); ++index) {
            if (symbols[index].value == value) {
                unsigned row, column;
                nio_vram_fill(x, y, 6, 8, bg);
                for (row = 0; row < 7; ++row)
                    for (column = 0; column < 5; ++column)
                        if (symbols[index].rows[row] & (16u >> column))
                            nio_vram_fill(x + column, y + row, 1, 1, fg);
                return;
            }
        }
    }
    draw_text(x, y, text, bg, fg);
}

bool ui_init(Ui *ui) {
    if (!ui) return false;
    ui_language_init();
    ui->initialized = false;
    ui->left_x = 0;
    ui->composition = NULL;
    ui->modifiers = 0;
    if (!nio_scrbuf_init()) return false;
    ui->initialized = true;
    nio_scrbuf_clear();
    nio_vram_draw();
    return true;
}

void ui_destroy(Ui *ui) {
    if (ui && ui->initialized) {
        ui_canvas_close(&composition_canvas);
        frame_composition = NULL;
        nio_scrbuf_free();
        ui->left_x = 0;
        ui->composition = NULL;
        ui->initialized = false;
    }
}

static size_t line_number_at(const Editor *editor, size_t offset) {
    size_t line = 1;
    size_t index;
    uint8_t value;
    for (index = 0; index < offset; ++index)
        if (text_buffer_get(editor->buffer, index, &value) && value == '\n') line++;
    return line;
}

static void draw_editor_row(Ui *ui, Editor *editor, size_t line_offset, size_t line_number,
                            size_t cursor_line, size_t cursor_column, int y) {
    size_t line_end = editor_line_end(editor, line_offset);
    size_t column, offset = line_offset;
    uint32_t value;
    char number[8];

    snprintf(number, sizeof(number), "%5lu", (unsigned long)line_number);
    draw_text(2, y, number, NIO_COLOR_WHITE, NIO_COLOR_LIGHTBLACK);
    for (column = 0; column < ui->left_x && offset < line_end; ++column)
        offset += editor_character_at(editor, offset, &value);
    if (column < ui->left_x) return;
    for (column = 0; column < VISIBLE_COLUMNS; ++column) {
        bool cursor = cursor_line == line_offset && cursor_column == ui->left_x + column;
        bool selected = editor_selected(editor, offset);
        int x = TEXT_X + (int)column * NIO_CHAR_WIDTH;
        int background = selected ? NIO_COLOR_LIGHTBLACK : cursor ? NIO_COLOR_BLUE : NIO_COLOR_WHITE;
        int foreground = selected || cursor ? NIO_COLOR_WHITE : NIO_COLOR_BLACK;
        bool end = offset == line_end;
        value = ' ';
        if (!end) offset += editor_character_at(editor, offset, &value);
        draw_character(x, y, value, background, foreground);
        if (cursor && selected) nio_vram_fill(x, y, 1, 8, NIO_COLOR_WHITE);
        if (end) break;
    }
}

void ui_draw(Ui *ui, Editor *editor, const char *message,
             bool caps_lock, unsigned modifiers) {
    TextBuffer *buffer;
    size_t size;
    size_t line_offset;
    size_t line_number;
    size_t cursor_line, cursor_column;
    unsigned row;
    char text[128], title[128], status[128], footer[128], encoding[128];
    const char *ctrl = modifiers & EDITOR_CTRL ? "Ctrl " : "";
    const char *shift = modifiers & EDITOR_SHIFT ? "Shift " : "";
    bool done = false;
    bool composing;

    if (!ui || !ui->initialized || !editor) return;
    composing = ui->composition &&
                ((ui->composition->preedit && ui->composition->preedit[0]) ||
                 ui->composition->count);
    if (composing) {
        if (!composition_canvas.gc && !ui_canvas_open(&composition_canvas)) {
            ui_message(L("Input method", "输入法", "Méthode de saisie"), L("Not enough memory for candidates", "候选字内存不足", "Mémoire insuffisante pour les candidats"));
            return;
        }
    } else if (!ui->composition && ui_language() == UI_ENGLISH && composition_canvas.gc) ui_canvas_close(&composition_canvas);
    editor->visible_rows = composing ? (NEDIT_COMPOSITION_Y - BODY_Y) / BODY_ROW_HEIGHT :
                                      NEDIT_VISIBLE_ROWS;
    editor_ensure_visible(editor);
    buffer = editor->buffer;
    size = text_buffer_size(buffer);
    cursor_line = editor_line_start(editor, editor->cursor_offset);
    cursor_column = editor_column(editor);
    if (cursor_column < VISIBLE_COLUMNS) ui->left_x = 0;
    else if (cursor_column < ui->left_x) ui->left_x = cursor_column;
    else if (cursor_column - ui->left_x >= VISIBLE_COLUMNS)
        ui->left_x = cursor_column - VISIBLE_COLUMNS + 1;
    nio_vram_fill(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, NIO_COLOR_WHITE);

    snprintf(text, sizeof(text), "nEdit-Legacy - %.14s", browser_base_name(text_buffer_path(buffer)));
    draw_text(2, 1, text, NIO_COLOR_WHITE, NIO_COLOR_BLACK);
    snprintf(text, sizeof(text), "%s%s%s%s", ctrl, shift, caps_lock ? "CAPS " : "",
             ui->composition ? "PY" : "INS");
    draw_text(178, 1, text, NIO_COLOR_WHITE, NIO_COLOR_BLUE);
    if (text_buffer_modified(buffer))
        draw_text(298, 1, "MOD", NIO_COLOR_WHITE, NIO_COLOR_LIGHTRED);

    snprintf(text, sizeof(text), "Ln:%lu Col:%lu UTF-8 Off:%lu Size:%lu",
             (unsigned long)editor_line_number(editor),
             (unsigned long)(cursor_column + 1),
             (unsigned long)editor->cursor_offset,
             (unsigned long)size);
    draw_text(2, 13, text, NIO_COLOR_WHITE, NIO_COLOR_LIGHTBLACK);
    nio_vram_fill(0, 27, SCREEN_WIDTH, 1, NIO_COLOR_GRAY);
    nio_vram_fill(34, 28, 1, 181, NIO_COLOR_GRAY);

    line_offset = editor->top_offset;
    line_number = line_number_at(editor, line_offset);
    for (row = 0; row < editor->visible_rows && !done; ++row) {
        size_t next;
        draw_editor_row(ui, editor, line_offset, line_number, cursor_line, cursor_column,
                        BODY_Y + (int)row * BODY_ROW_HEIGHT);
        next = editor_next_line(editor, line_offset);
        if (next == line_offset) {
            done = true;
        } else {
            line_offset = next;
            line_number++;
        }
    }

    nio_vram_fill(0, 211, SCREEN_WIDTH, 1, NIO_COLOR_GRAY);
    if (message && message[0]) {
        snprintf(text, sizeof(text), "%.52s", message);
        draw_text(2, 220, text, NIO_COLOR_WHITE, NIO_COLOR_BLUE);
    } else {
        draw_text(2, 220, "Ctrl+S save/back Menu actions Esc home",
                  NIO_COLOR_WHITE, NIO_COLOR_LIGHTBLACK);
    }
    snprintf(text, sizeof(text), "Disk:%s  Flag next input method",
             text_encoding_name(text_buffer_encoding(buffer)));
    draw_text(2, 232, text, NIO_COLOR_WHITE, NIO_COLOR_LIGHTBLACK);
    if (ui_language() != UI_ENGLISH &&
        (composition_canvas.gc || ui_canvas_open(&composition_canvas))) {
        snprintf(title, sizeof(title), "nEdit-Legacy - %.15s  %s%s",
                 browser_base_name(text_buffer_path(buffer)), ui->composition ? "PY" : "INS",
                 text_buffer_modified(buffer) ? L(" MOD", " 已修改", " MOD") : "");
        snprintf(status, sizeof(status), L("%s%s%sLn:%lu Col:%lu Off:%lu Size:%lu", "%s%s%s行:%lu 列:%lu 偏移:%lu 大小:%lu", "%s%s%sLig:%lu Col:%lu Pos:%lu Taille:%lu"),
                 ctrl, shift, caps_lock ? L("CAPS ", "大写 ", "MAJ ") : "",
                 (unsigned long)editor_line_number(editor), (unsigned long)(cursor_column + 1),
                 (unsigned long)editor->cursor_offset, (unsigned long)size);
        snprintf(footer, sizeof(footer), "%s", message && message[0] ? message :
                 L("Ctrl+S save/back  Menu actions  Esc home", "Ctrl+S 保存/主页　Menu 操作　Esc 主页", "Ctrl+S enr./accueil  Menu actions  Esc accueil"));
        snprintf(encoding, sizeof(encoding), L("Disk:%s  Flag next input method", "磁盘:%s　Flag 切换输入法", "Disque:%s  Flag saisie suivante"),
                 text_encoding_name(text_buffer_encoding(buffer)));
        frame_title = title; frame_status = status; frame_footer = footer; frame_encoding = encoding;
    }
    frame_composition = composing ? ui->composition : NULL;
    nio_vram_draw();
    frame_composition = NULL;
    frame_title = NULL;
}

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
    UiCanvas canvas;
    int choice;
    const char *options[] = {L("1  Save", "1  保存", "1  Enregistrer"), L("2  Discard changes", "2  放弃更改", "2  Abandonner les modifications"), L("3  Cancel", "3  取消", "3  Annuler")};
    if (!ui || !ui->initialized) return 3;
    ui_canvas_close(&composition_canvas);
    if (!ui_canvas_open(&canvas)) return 3;
    choice = ui_menu(&canvas, L("Save changes?", "保存更改？", "Enregistrer les modifications ?"), options, 3, 0);
    ui_canvas_close(&canvas);
    return choice < 0 ? 3 : choice + 1;
}

char *ui_choose_file(Ui *ui, const char *initial_path, bool *create, bool home) {
    const char *items[] = {
        L("Browse files", "浏览文件", "Parcourir les fichiers"), L("Enter path", "输入路径", "Saisir un chemin"), L("Create file", "新建文件", "Créer un fichier"), L("Help", "帮助", "Aide"), L("About nEdit-Legacy", "关于 nEdit-Legacy", "À propos de nEdit-Legacy"),
        L("Settings", "设置", "Réglages"), L("File associations", "文件关联", "Associations de fichiers"),
        home ? L("Exit nEdit-Legacy", "退出 nEdit-Legacy", "Quitter nEdit-Legacy") : L("Cancel", "取消", "Annuler")
    };
    UiCanvas canvas;
    unsigned selected = 0;
    if (create) *create = false;
    if (!ui || !ui->initialized) return NULL;
    ui_canvas_close(&composition_canvas);
    for (;;) {
        char *path = NULL;
        int action;
        if (!ui_canvas_open(&canvas)) return NULL;
        action = ui_menu(&canvas, home ? UI_PROGRAM : L("nEdit-Legacy - Open", "nEdit-Legacy - 打开", "nEdit-Legacy - Ouvrir"), items, sizeof(items) / sizeof(items[0]), selected);
        if (action == 0) path = browser_choose_file(&canvas, initial_path, NEDIT_PATH_MAX);
        ui_canvas_close(&canvas);
        if (action < 0) return NULL;
        selected = (unsigned)action++;
        if (action == 1) {
            if (path) return path;
        } else if (action == 2) {
            path = ui_prompt(L("nEdit-Legacy - Open", "nEdit-Legacy - 打开", "nEdit-Legacy - Ouvrir"), L("File path", "文件路径", "Chemin du fichier"),
                             initial_path && initial_path[0] ? initial_path : get_documents_dir());
            if (path) return path;
        } else if (action == 3) {
            char suggested[NEDIT_PATH_MAX];
            snprintf(suggested, sizeof(suggested), "%s/new.txt", get_documents_dir());
            path = ui_prompt(L("nEdit-Legacy - New File", "nEdit-Legacy - 新建文件", "nEdit-Legacy - Nouveau fichier"), L("New file path", "新文件路径", "Chemin du nouveau fichier"), suggested);
            if (path) {
                if (create) *create = true;
                return path;
            }
        } else if (action == 4) show_information(ui, false);
        else if (action == 5) show_information(ui, true);
        else if (action == 6) settings_show();
        else if (action == 7) association_show("txt");
        else return NULL;
    }
}

InputAction ui_show_menu(Ui *ui) {
    static const struct {
        const char *label, *chinese, *french;
        InputAction action;
    } items[] = {
        {"Insert symbol             Catalog", "插入符号　Catalog", "Insérer un symbole        Catalog", INPUT_SYMBOLS},
        {"Save and return home      Ctrl+S", "保存并返回主页　Ctrl+S", "Enregistrer et accueil    Ctrl+S", INPUT_SAVE},
        {"Save As and return home", "另存为并返回主页", "Enregistrer sous et accueil", INPUT_SAVE_AS},
        {"Open file                 Ctrl+O", "打开文件　Ctrl+O", "Ouvrir un fichier         Ctrl+O", INPUT_OPEN},
        {"Create file               Ctrl+N", "新建文件　Ctrl+N", "Créer un fichier          Ctrl+N", INPUT_NEW},
        {"Reload                    Ctrl+R", "重新载入　Ctrl+R", "Recharger                 Ctrl+R", INPUT_RELOAD},
        {"Go To Line                Ctrl+G", "跳转到行　Ctrl+G", "Aller à la ligne          Ctrl+G", INPUT_GOTO},
        {"Delete next character     Ctrl+Del", "删除后一个字　Ctrl+Del", "Effacer le caractère suivant", INPUT_DELETE},
        {"Document start            Ctrl+Up", "文首　Ctrl+上", "Début du document         Ctrl+Haut", INPUT_DOCUMENT_HOME},
        {"Document end              Ctrl+Down", "文尾　Ctrl+下", "Fin du document           Ctrl+Bas", INPUT_DOCUMENT_END},
        {"Send selection   Ctrl+Shift+C", "发送选区　Ctrl+Shift+C", "Envoyer la sélection  Ctrl+Maj+C", INPUT_SEND},
        {"Settings", "设置", "Réglages", INPUT_SETTINGS},
        {"Reopen with encoding", "按编码重新打开", "Rouvrir avec un encodage", INPUT_REOPEN_ENCODING},
        {"Convert and save encoding", "转换编码并保存", "Convertir et enregistrer", INPUT_SAVE_ENCODING},
        {"Help", "帮助", "Aide", INPUT_NONE},
        {"About", "关于", "À propos", INPUT_NONE},
        {"File associations", "文件关联", "Associations de fichiers", INPUT_NONE},
        {"Return home               Esc", "返回主页　Esc", "Retour à l’accueil        Esc", INPUT_EXIT},
    };
    const char *labels[sizeof(items) / sizeof(items[0])];
    UiCanvas canvas;
    static unsigned selected;
    unsigned index, count = sizeof(items) / sizeof(items[0]);
    if (!ui || !ui->initialized) return INPUT_NONE;
    for (index = 0; index < count; ++index)
        labels[index] = L(items[index].label, items[index].chinese, items[index].french);
    ui_canvas_close(&composition_canvas);
    for (;;) {
        int choice;
        if (!ui_canvas_open(&canvas)) return INPUT_NONE;
        choice = ui_menu(&canvas, L("nEdit-Legacy - Edit menu", "nEdit-Legacy - 编辑菜单", "nEdit-Legacy - Édition"), labels, count, selected);
        ui_canvas_close(&canvas);
        if (choice < 0) return INPUT_NONE;
        selected = (unsigned)choice;
        if (items[selected].action != INPUT_NONE) return items[selected].action;
        if (!strcmp(items[selected].label, "File associations")) association_show("txt");
        else show_information(ui, !strcmp(items[selected].label, "About"));
    }
}

uint32_t ui_choose_symbol(Ui *ui) {
    static const char punctuation[] = "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
    const unsigned punctuation_count = sizeof(punctuation) - 1;
    const unsigned count = punctuation_count + sizeof(symbols) / sizeof(symbols[0]);
    KeyRepeat repeat = {0};
    UiCanvas canvas;
    const UiTheme *theme = &ui_themes[0];
    unsigned selected = 0;
    if (!ui || !ui->initialized) return 0;
    if (!ui_canvas_open(&canvas)) return 0;
    for (;;) {
        unsigned index, start = selected / 24 * 24;
        SymbolStep step;
        char label[80];
        uint32_t value = selected < punctuation_count ? (uint8_t)punctuation[selected] :
                         symbols[selected - punctuation_count].value;
        ui_canvas_begin(&canvas);
        snprintf(label, sizeof(label), L("Symbols  %u/%u", "符号　%u/%u", "Symboles  %u/%u"), selected / 24 + 1, (count + 23) / 24);
        ui_draw_header(canvas.gc, theme, label);
        for (index = start; index < start + 24 && index < count; ++index) {
            int x = 10 + (index - start) % 6 * 51;
            int y = 34 + (index - start) / 6 * 36;
            int bg = index == selected ? theme->highlight_bg : theme->bg;
            int fg = index == selected ? theme->highlight_fg : theme->fg;
            uint32_t code = index < punctuation_count ? (uint8_t)punctuation[index] :
                            symbols[index - punctuation_count].value;
            uint16_t text[2] = {code, 0};
            ui_fill(canvas.gc, x, y, 44, 28, bg);
            ui_draw_u16(canvas.gc, text, x + 16, y + 5, Regular11, fg);
        }
        snprintf(label, sizeof(label), "U+%04lX  %s", (unsigned long)value,
                 selected < punctuation_count ? L("Punctuation", "标点", "Ponctuation") :
                 L(symbols[selected - punctuation_count].name, symbols[selected - punctuation_count].chinese, symbols[selected - punctuation_count].french));
        ui_draw_row_text(canvas.gc, label, 8, 188, 304, Regular9, theme->fg);
        ui_draw_footer(canvas.gc, theme, L("Arrows choose  Tab page  Enter insert  Esc cancel", "方向键 选择　Tab 翻页　Enter 插入　Esc 取消", "Flèches choisir  Tab page  Entrée insérer  Esc retour"));
        ui_canvas_end(&canvas);
        lcd_blit(ui_canvas_pixels(&canvas), SCR_320x240_565);
        step = editor_symbol_step(&repeat, &selected, count, 6, start + 24);
        if (step != SYMBOL_MOVE) {
            ui_canvas_close(&canvas);
            return step == SYMBOL_ACCEPT ? value : 0;
        }
    }
}
