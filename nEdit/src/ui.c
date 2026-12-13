#include "ui.h"
#include "settings.h"
#include "ime_ui.h"

#include <libndls.h>
#include "common/draw.h"
#include "common/ui.h"
#include "common/association.h"
#include "common/browser_ui.h"
#include "common/editor_keys.h"
#include "common/editor_symbols.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UI_PROGRAM "nEdit"
#include "information.h"

#define L(en, zh, fr) ui_text(en, zh, fr)

#define EDITOR_FONT Regular11

static Gc graphics;
static UiCanvas canvas;
static int cell_width, digit_width, row_height, text_x;
static int ascii_widths[95];
static const UiTheme *theme = &ui_themes[0];


static void begin_screen(const char *title) {
    ui_canvas_begin(&canvas);
    ui_draw_header(graphics, theme, title);
}

static void finish_screen(const char *hint) {
    if (hint) ui_draw_footer(graphics, theme, hint);
    ui_canvas_end(&canvas);
    lcd_blit(ui_canvas_pixels(&canvas), SCR_320x240_565);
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
    {0x00b7, "middle dot", "中点", "point médian"}
};

static void character_text(uint32_t value, uint16_t text[3]) {
    text[0] = text[1] = text[2] = 0;
    if (value == '\r') return;
    if (value == '\t') value = ' ';
    if (value > 0xffff) {
        uint32_t pair = value - 0x10000;
        text[0] = 0xd800 | (pair >> 10);
        text[1] = 0xdc00 | (pair & 0x3ff);
    } else text[0] = editor_glyph(value);
}

static int character_width(const uint16_t text[3]) {
    if (!text[0]) return 0;
    if (!text[1] && text[0] >= 32 && text[0] <= 126) return ascii_widths[text[0] - 32];
    return gui_gc_getStringWidth(graphics, EDITOR_FONT, (char *)text, 0, text[1] ? 2 : 1);
}

static void draw_editor_text(const uint16_t *text, int x, int y, int rgb) {
    gui_gc_setFont(graphics, EDITOR_FONT);
    gui_gc_setColorRGB(graphics, (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
    /* Reserve three descender pixels and one inter-line pixel below the baseline. */
    gui_gc_drawString(graphics, (char *)text, x, y + row_height - 4,
                      GC_SM_BASELINE | GC_SM_NORMAL);
}

static void draw_character(int x, int y, uint32_t value, int bg, int fg) {
    uint16_t text[3];
    character_text(value, text);
    ui_fill(graphics, x, y, cell_width, row_height, bg);
    gui_gc_clipRect(graphics, x, y, cell_width, row_height, GC_CRO_SET);
    draw_editor_text(text, x, y, fg);
    gui_gc_clipRect(graphics, 0, 0, UI_WIDTH, UI_HEIGHT, GC_CRO_SET);
}

bool ui_init(Ui *ui) {
    unsigned value;
    size_t index;
    if (!ui) return false;
    ui_language_init();
    if (!ui_canvas_open(&canvas)) return false;
    graphics = canvas.gc;
    ui_canvas_begin(&canvas);
    cell_width = digit_width = 1;
    row_height = ui_line_height(graphics, EDITOR_FONT);
    for (value = 32; value <= 126; ++value) {
        uint16_t text[2] = {value, 0};
        int width = gui_gc_getStringWidth(graphics, EDITOR_FONT, (char *)text, 0, 1);
        ascii_widths[value - 32] = width;
        if (width > cell_width) cell_width = width;
        if (value >= '0' && value <= '9' && width > digit_width) digit_width = width;
    }
    for (index = 0; index < sizeof(symbols) / sizeof(symbols[0]); ++index) {
        uint16_t text[2] = {symbols[index].value, 0};
        int width = gui_gc_getStringWidth(graphics, EDITOR_FONT, (char *)text, 0, 1);
        if (width > cell_width) cell_width = width;
    }
    ui_canvas_end(&canvas);
    ui->left_x = 0;
    ui->composition = NULL;
    ui->modifiers = 0;
    ui->initialized = true;
    return true;
}

void ui_destroy(Ui *ui) {
    if (ui && ui->initialized) {
        ui_canvas_close(&canvas);
        graphics = NULL;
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

static void draw_editor_run(uint16_t *text, int units, int x, int y, int width, bool selected) {
    if (selected) ui_fill(graphics, x, y, width, row_height, theme->accent);
    text[units] = 0;
    draw_editor_text(text, x, y, selected ? theme->bg : theme->fg);
}

static void draw_editor_row(Editor *editor, size_t line_offset, size_t line_number,
                            size_t cursor_line, size_t left_x, int cursor_x, int y) {
    size_t line_end = editor_line_end(editor, line_offset);
    size_t offset = line_offset, pixels = 0;
    int width = UI_WIDTH - text_x - 4;
    bool active = cursor_line == line_offset;
    int background = active ? theme->highlight_bg : theme->bg;
    char number[24];
    uint16_t line[UI_LINE_UNITS];
    int units = 0, line_x = text_x, line_width = 0;
    bool selected = false;

    ui_fill(graphics, text_x, y, UI_WIDTH - text_x, row_height, background);
    if (active) ui_fill(graphics, 0, y, text_x - 4, row_height, theme->highlight_bg);
    snprintf(number, sizeof(number), "%lu", (unsigned long)line_number);
    ui_utf8_to_u16(number, line, UI_LINE_UNITS);
    draw_editor_text(line, text_x - 8 - (int)strlen(number) * digit_width,
                     y, active ? theme->accent : theme->muted);
    gui_gc_clipRect(graphics, text_x, y, width, row_height, GC_CRO_SET);
    while (offset <= line_end && pixels < left_x + (size_t)width) {
        uint32_t value = ' ';
        uint16_t text[3];
        int advance;
        size_t length = offset < line_end ? editor_character_at(editor, offset, &value) : 1;
        character_text(value, text);
        advance = character_width(text);
        if (text[0] && pixels + advance > left_x) {
            bool highlight = editor_selected(editor, offset);
            int count = text[1] ? 2 : 1;
            if (offset == line_end && !highlight) break;
            if (units && (highlight != selected || units + count >= UI_LINE_UNITS)) {
                draw_editor_run(line, units, line_x, y, line_width, selected);
                units = 0;
            }
            if (!units) {
                line_x = pixels >= left_x ? text_x + (int)(pixels - left_x) :
                                            text_x - (int)(left_x - pixels);
                line_width = 0;
                selected = highlight;
            }
            line[units++] = text[0];
            if (text[1]) line[units++] = text[1];
            line_width += advance;
        }
        offset += length;
        pixels += advance;
    }
    if (units) draw_editor_run(line, units, line_x, y, line_width, selected);
    if (active) ui_fill(graphics, cursor_x, y + 1, 1, row_height - 2,
                        editor_selected(editor, editor->cursor_offset) ? theme->bg : theme->accent);
    gui_gc_clipRect(graphics, 0, 0, UI_WIDTH, UI_HEIGHT, GC_CRO_SET);
}

void ui_draw(Ui *ui, Editor *editor, const char *message,
             bool caps_lock, unsigned modifiers) {
    TextBuffer *buffer;
    size_t size;
    size_t line_offset;
    size_t line_number;
    size_t cursor_line, cursor_column = 0, cursor_pixels = 0, cursor_line_number, number;
    unsigned row, digits = 2;
    char text[128], size_text[32];
    int width, cursor_x;
    bool composing = ui && ui->composition && ui->composition->preedit[0];
    int body_end = composing ? NEDIT_COMPOSITION_Y : UI_EDITOR_STATUS_Y;
    bool done = false;

    if (!ui || !ui->initialized || !editor) return;
    buffer = editor->buffer;
    cursor_line_number = editor_line_number(editor);
    editor->visible_rows = (body_end - UI_EDITOR_Y) / row_height;
    for (number = cursor_line_number + editor->visible_rows; number >= 100; number /= 10)
        ++digits;
    text_x = (int)digits * digit_width + 12;
    width = UI_WIDTH - text_x - 4;
    editor_ensure_visible(editor);
    size = text_buffer_size(buffer);
    cursor_line = editor_line_start(editor, editor->cursor_offset);
    ui_canvas_begin(&canvas);
    for (size_t offset = cursor_line; offset < editor->cursor_offset; ++cursor_column) {
        uint32_t value;
        uint16_t character[3];
        offset += editor_character_at(editor, offset, &value);
        character_text(value, character);
        cursor_pixels += character_width(character);
    }
    if (cursor_pixels <= (size_t)(width - 2)) ui->left_x = 0;
    else if (cursor_pixels < ui->left_x ||
             cursor_pixels - ui->left_x > (size_t)(width - 2))
        ui->left_x = cursor_pixels - width + 2;
    cursor_x = text_x + (int)(cursor_pixels - ui->left_x);
    ui_draw_editor_header(graphics, theme, "nEdit", browser_base_name(text_buffer_path(buffer)),
                           text_buffer_modified(buffer), ui->composition ? L("PY", "拼音", "PY") : L("INS", "插入", "INS"));
    ui_fill(graphics, 0, UI_EDITOR_Y, text_x - 4, body_end - UI_EDITOR_Y, 0xf3f3f3);
    ui_fill(graphics, text_x - 4, UI_EDITOR_Y, 1, body_end - UI_EDITOR_Y, 0xdddddd);

    line_offset = editor->top_offset;
    line_number = line_number_at(editor, line_offset);
    for (row = 0; row < editor->visible_rows && !done; ++row) {
        size_t next;
        draw_editor_row(editor, line_offset, line_number, cursor_line, ui->left_x,
                        cursor_x, UI_EDITOR_Y + (int)row * row_height);
        next = editor_next_line(editor, line_offset);
        if (next == line_offset) {
            done = true;
        } else {
            line_offset = next;
            line_number++;
        }
    }
    snprintf(text, sizeof(text), L("%s%s%sLn %lu  Col %lu", "%s%s%s行 %lu　列 %lu", "%s%s%sLig %lu  Col %lu"),
             modifiers & EDITOR_CTRL ? "Ctrl " : "", modifiers & EDITOR_SHIFT ? "Shift " : "",
             caps_lock ? L("CAPS ", "大写 ", "MAJ ") : "",
             (unsigned long)cursor_line_number, (unsigned long)(cursor_column + 1));
    snprintf(size_text, sizeof(size_text), "%lu U8 %s", (unsigned long)size,
             text_encoding_name(text_buffer_encoding(buffer)));
    if (composing) ime_ui_draw(graphics, ui->composition);
    else ui_draw_editor_status(graphics, theme, text, size_text);

    finish_screen(composing ? L("Flag next  1-5 choose  Esc clear", "Flag 换页　1-5 选择　Esc 清除", "Flag suivant  1-5 choisir  Esc effacer") :
                  (message && message[0] ? message : L("Flag input  Ctrl+S save  Menu actions", "Flag 输入法　Ctrl+S 保存　Menu 菜单", "Flag saisie  Ctrl+S enregistrer  Menu actions")));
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
    const char *items[] = {L("Save", "保存", "Enregistrer"), L("Discard changes", "放弃更改", "Abandonner les modifications"), L("Cancel", "取消", "Annuler")};
    int choice;
    if (!ui || !ui->initialized) return 3;
    choice = ui_menu(&canvas, L("nEdit - Save changes?", "nEdit - 保存更改？", "nEdit - Enregistrer les modifications ?"), items, 3, 0);
    return choice < 0 ? 3 : choice + 1;
}


char *ui_choose_file(Ui *ui, const char *initial_path, bool *create, bool home) {
    const char *items[] = {
        L("Browse files", "浏览文件", "Parcourir les fichiers"), L("Enter path", "输入路径", "Saisir un chemin"), L("Create file", "新建文件", "Créer un fichier"), L("Help", "帮助", "Aide"), L("About nEdit", "关于 nEdit", "À propos de nEdit"),
        L("Settings", "设置", "Réglages"), L("File associations", "文件关联", "Associations de fichiers"),
        home ? L("Exit nEdit", "退出 nEdit", "Quitter nEdit") : L("Cancel", "取消", "Annuler")
    };
    unsigned selected = 0;
    if (create) *create = false;
    if (!ui || !ui->initialized) return NULL;
    for (;;) {
        char *path;
        int action;
        action = ui_menu(&canvas, home ? UI_PROGRAM : L("nEdit - Open", "nEdit - 打开", "nEdit - Ouvrir"), items, sizeof(items) / sizeof(items[0]), selected);
        if (action < 0) return NULL;
        selected = (unsigned)action++;
        if (action == 1) {
            path = browser_choose_file(&canvas, initial_path, NEDIT_PATH_MAX);
            if (path) return path;
        } else if (action == 2) {
            path = ui_prompt(L("nEdit - Open", "nEdit - 打开", "nEdit - Ouvrir"), L("File path", "文件路径", "Chemin du fichier"),
                             initial_path && initial_path[0] ? initial_path : get_documents_dir());
            if (path) return path;
        } else if (action == 3) {
            char suggested[NEDIT_PATH_MAX];
            snprintf(suggested, sizeof(suggested), "%s/new.txt", get_documents_dir());
            path = ui_prompt(L("nEdit - New File", "nEdit - 新建文件", "nEdit - Nouveau fichier"), L("New file path", "新文件路径", "Chemin du nouveau fichier"), suggested);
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
    static unsigned selected;
    unsigned index, count = sizeof(items) / sizeof(items[0]);
    if (!ui || !ui->initialized) return INPUT_NONE;
    for (index = 0; index < count; ++index)
        labels[index] = L(items[index].label, items[index].chinese, items[index].french);
    for (;;) {
        int choice = ui_menu(&canvas, L("nEdit - Edit menu", "nEdit - 编辑菜单", "nEdit - Édition"), labels, count, selected);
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
    unsigned selected = 0;
    if (!ui || !ui->initialized) return 0;
    for (;;) {
        unsigned index, start = selected / 24 * 24;
        SymbolStep step;
        char label[80];
        uint32_t value = selected < punctuation_count ? (uint8_t)punctuation[selected] :
                         symbols[selected - punctuation_count].value;
        snprintf(label, sizeof(label), L("Symbols  %u/%u", "符号　%u/%u", "Symboles  %u/%u"), selected / 24 + 1, (count + 23) / 24);
        begin_screen(label);
        for (index = start; index < start + 24 && index < count; ++index) {
            int x = 10 + (index - start) % 6 * 51;
            int y = 34 + (index - start) / 6 * 36;
            int bg = index == selected ? theme->highlight_bg : theme->bg;
            int fg = index == selected ? theme->highlight_fg : theme->fg;
            uint32_t code = index < punctuation_count ? (uint8_t)punctuation[index] :
                            symbols[index - punctuation_count].value;
            ui_fill(graphics, x, y, 44, 28, bg);
            draw_character(x + (44 - cell_width) / 2, y + 7, code, bg, fg);
        }
        snprintf(label, sizeof(label), "U+%04lX  %s", (unsigned long)value,
                 selected < punctuation_count ? L("Punctuation", "标点", "Ponctuation") : L(symbols[selected - punctuation_count].name,
                   symbols[selected - punctuation_count].chinese, symbols[selected - punctuation_count].french));
        ui_draw_row_text(graphics, label, 8, 188, 304, Regular9, theme->fg);
        finish_screen(L("Arrows choose  Tab page  Enter insert  Esc cancel", "方向键 选择　Tab 翻页　Enter 插入　Esc 取消", "Flèches choisir  Tab page  Entrée insérer  Esc retour"));
        step = editor_symbol_step(&repeat, &selected, count, 6, start + 24);
        if (step != SYMBOL_MOVE) return step == SYMBOL_ACCEPT ? value : 0;
    }
}
