#include "ui.h"
#include "version.h"
#include "settings.h"
#include "ime_ui.h"

#include <libndls.h>
#include "common/draw.h"
#include "common/ui.h"
#include "common/association.h"
#include "common/browser.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define L(en, zh) ui_text(en, zh, en)

#define BROWSER_VISIBLE_ROWS (UI_VISIBLE_ROWS - 1)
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
    const char *chinese;
} Symbol;

static const Symbol symbols[] = {
    {0x03b1, "alpha", "alpha"}, {0x03b2, "beta", "beta"}, {0x03b3, "gamma", "gamma"},
    {0x03b4, "delta", "delta"}, {0x03b5, "epsilon", "epsilon"}, {0x03b6, "zeta", "zeta"},
    {0x03b7, "eta", "eta"}, {0x03b8, "theta", "theta"}, {0x03b9, "iota", "iota"},
    {0x03ba, "kappa", "kappa"}, {0x03bb, "lambda", "lambda"}, {0x03bc, "mu", "mu"},
    {0x03bd, "nu", "nu"}, {0x03be, "xi", "xi"}, {0x03bf, "omicron", "omicron"},
    {0x03c0, "pi", "pi"}, {0x03c1, "rho", "rho"}, {0x03c3, "sigma", "sigma"},
    {0x03c4, "tau", "tau"}, {0x03c5, "upsilon", "upsilon"}, {0x03c6, "phi", "phi"},
    {0x03c7, "chi", "chi"}, {0x03c8, "psi", "psi"}, {0x03c9, "omega", "omega"},
    {0x0393, "Gamma", "Gamma"}, {0x0394, "Delta", "Delta"}, {0x0398, "Theta", "Theta"},
    {0x039b, "Lambda", "Lambda"}, {0x039e, "Xi", "Xi"}, {0x03a0, "Pi", "Pi"},
    {0x03a3, "Sigma", "Sigma"}, {0x03a6, "Phi", "Phi"}, {0x03a8, "Psi", "Psi"},
    {0x03a9, "Omega", "Omega"}, {0x00b0, "degree", "度"}, {0x00b1, "plus/minus", "正负号"},
    {0x00b2, "squared", "平方"}, {0x00b3, "cubed", "立方"}, {0x00d7, "multiply", "乘号"},
    {0x00f7, "divide", "除号"}, {0x221a, "square root", "平方根"}, {0x221e, "infinity", "无穷"},
    {0x2264, "less/equal", "小于等于"}, {0x2265, "greater/equal", "大于等于"}, {0x2260, "not equal", "不等于"},
    {0x2248, "approximate", "约等于"}, {0x222b, "integral", "积分"}, {0x2202, "partial", "偏导数"},
    {0x2207, "nabla", "梯度"}, {0x2211, "sum", "求和"}, {0x220f, "product", "连乘"},
    {0x2190, "left arrow", "左箭头"}, {0x2192, "right arrow", "右箭头"}, {0x21d2, "implies", "蕴含"},
    {0x00b7, "middle dot", "中点"}
};

static void character_text(uint32_t value, uint16_t text[3]) {
    text[0] = text[1] = text[2] = 0;
    if (value == '\r') return;
    if (value == '\t') value = ' ';
    if (value > 0xffff) {
        uint32_t pair = value - 0x10000;
        text[0] = 0xd800 | (pair >> 10);
        text[1] = 0xdc00 | (pair & 0x3ff);
    } else text[0] = value;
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

static const char *base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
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

static void draw_editor_row(Editor *editor, size_t line_offset, size_t line_number,
                            size_t cursor_line, size_t left_x, int cursor_x, int y) {
    size_t line_end = editor_line_end(editor, line_offset);
    size_t offset = line_offset, pixels = 0;
    int width = UI_WIDTH - text_x - 4;
    bool active = cursor_line == line_offset;
    int background = active ? theme->highlight_bg : theme->bg;
    char number[24];
    uint16_t line[UI_LINE_UNITS];
    int units = 0, line_x = text_x;

    ui_fill(graphics, text_x, y, UI_WIDTH - text_x, row_height, background);
    if (active) ui_fill(graphics, 0, y, text_x - 4, row_height, theme->highlight_bg);
    snprintf(number, sizeof(number), "%lu", (unsigned long)line_number);
    ui_utf8_to_u16(number, line, UI_LINE_UNITS);
    draw_editor_text(line, text_x - 8 - (int)strlen(number) * digit_width,
                     y, active ? theme->accent : theme->muted);
    gui_gc_clipRect(graphics, text_x, y, width, row_height, GC_CRO_SET);
    while (offset < line_end && pixels < left_x + (size_t)width) {
        uint32_t value;
        uint16_t text[3];
        int advance;
        offset += editor_character_at(editor, offset, &value);
        character_text(value, text);
        advance = character_width(text);
        if (text[0] && pixels + advance > left_x) {
            int x = pixels >= left_x ? text_x + (int)(pixels - left_x) :
                                      text_x - (int)(left_x - pixels);
            int count = text[1] ? 2 : 1;
            if (units + count >= UI_LINE_UNITS) {
                line[units] = 0;
                draw_editor_text(line, line_x, y, theme->fg);
                units = 0;
            }
            if (!units) line_x = x;
            line[units++] = text[0];
            if (text[1]) line[units++] = text[1];
        }
        pixels += advance;
    }
    if (units) {
        line[units] = 0;
        draw_editor_text(line, line_x, y, theme->fg);
    }
    if (active) ui_fill(graphics, cursor_x, y + 1, 1, row_height - 2, theme->accent);
    gui_gc_clipRect(graphics, 0, 0, UI_WIDTH, UI_HEIGHT, GC_CRO_SET);
}

void ui_draw(Ui *ui, Editor *editor, const char *message,
             bool caps_lock, bool sticky_keys) {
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
    ui_draw_editor_header(graphics, theme, "nEdit", base_name(text_buffer_path(buffer)),
                           text_buffer_modified(buffer), ui->composition ? L("PY", "拼音") : L("INS", "插入"));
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
    snprintf(text, sizeof(text), L("Ln %lu  Col %lu%s%s", "行 %lu　列 %lu%s%s"),
             (unsigned long)cursor_line_number, (unsigned long)(cursor_column + 1),
             caps_lock ? L("  CAPS", " 大写") : "", sticky_keys ? L("  STKY", " 粘滞") : "");
    snprintf(size_text, sizeof(size_text), "%lu U8 %s", (unsigned long)size,
             text_encoding_name(text_buffer_encoding(buffer)));
    if (composing) ime_ui_draw(graphics, ui->composition);
    else ui_draw_editor_status(graphics, theme, text, size_text);

    finish_screen(composing ? L("Flag next  1-5 choose  Esc clear", "Flag 换页　1-5 选择　Esc 清除") :
                  (message && message[0] ? message : L("Flag input  Ctrl+S save  Menu actions", "Flag 输入法　Ctrl+S 保存　Menu 菜单")));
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
    const char *items[] = {L("Save", "保存"), L("Discard changes", "放弃更改"), L("Cancel", "取消")};
    int choice;
    if (!ui || !ui->initialized) return 3;
    choice = ui_menu(&canvas, L("nEdit - Save changes?", "nEdit - 保存更改？"), items, 3, 0);
    return choice < 0 ? 3 : choice + 1;
}


static int wait_browser_key(void) {
    for (;;) {
        if (isKeyPressed(KEY_NSPIRE_UP)) return 1;
        if (isKeyPressed(KEY_NSPIRE_DOWN)) return 2;
        if (isKeyPressed(KEY_NSPIRE_RET) || isKeyPressed(KEY_NSPIRE_ENTER) ||
            isKeyPressed(KEY_NSPIRE_CLICK)) return 3;
        if (isKeyPressed(KEY_NSPIRE_ESC)) return 4;
        msleep(10);
    }
}

static char *browse_for_file(Ui *ui, const char *initial) {
    BrowserItem *items;
    char directory[NEDIT_PATH_MAX];
    char parent_selection[BROWSER_NAME_MAX] = "";
    const char *documents = get_documents_dir();
    size_t count = 0, selected = 0, top = 0;
    char *result = NULL;
    if (!ui || !ui->initialized ||
        !browser_initial_directory(directory, sizeof(directory), initial, documents)) return NULL;
    items = (BrowserItem *)malloc(BROWSER_MAX_ITEMS * sizeof(*items));
    if (!items) {
        ui_message(L("Open failed", "打开失败"), L("Not enough memory for browser", "文件浏览器内存不足"));
        return NULL;
    }
    for (;;) {
        char text[NEDIT_PATH_MAX + 16];
        size_t row;
        int key;
        if (!browser_load_directory(directory, items, &count, sizeof(directory))) {
            ui_message(L("Open failed", "打开失败"), L("Cannot read this directory", "无法读取此目录"));
            break;
        }
        if (parent_selection[0]) {
            selected = browser_find_item(items, count, parent_selection);
            parent_selection[0] = '\0';
        }
        if (selected >= count) selected = count ? count - 1 : 0;
        if (top > selected) top = selected;
        if (selected >= top + BROWSER_VISIBLE_ROWS) top = selected - BROWSER_VISIBLE_ROWS + 1;
        snprintf(text, sizeof(text), L("Open: %s", "打开：%s"), base_name(directory));
        begin_screen(text);
        ui_draw_row_text(graphics, directory, 8, UI_LIST_Y, 304, Regular9, theme->muted);
        for (row = 0; row < BROWSER_VISIBLE_ROWS && top + row < count; ++row) {
            size_t index = top + row;
            ui_draw_file_row(graphics, theme, UI_LIST_Y + UI_ROW_HEIGHT + (int)row * UI_ROW_HEIGHT,
                             items[index].name, items[index].is_directory, index == selected);
        }
        if (!count) ui_draw_row_text(graphics, L("(empty directory)", "（空目录）"), 10,
                                      UI_LIST_Y + UI_ROW_HEIGHT, 300, Regular10, theme->muted);
        finish_screen(L("Enter open/enter dir  Esc up/back", "Enter 打开　Esc 返回上级"));
        key = wait_browser_key();
        wait_no_key_pressed();
        if (key == 1 && count) selected = selected ? selected - 1 : count - 1;
        else if (key == 2 && count) selected = selected + 1 < count ? selected + 1 : 0;
        else if (key == 3 && count) {
            char full[NEDIT_PATH_MAX];
            if (!browser_join_path(full, sizeof(full), directory, items[selected].name))
                ui_message(L("Open failed", "打开失败"), L("Selected path is too long", "所选路径过长"));
            else if (items[selected].is_directory) {
                strcpy(directory, full); selected = top = 0;
            } else {
                size_t length = strlen(full);
                result = (char *)malloc(length + 1);
                if (result) memcpy(result, full, length + 1);
                break;
            }
        } else if (key == 4) {
            if (!strcmp(directory, documents)) break;
            snprintf(parent_selection, sizeof(parent_selection), "%s", base_name(directory));
            browser_parent_directory(directory, documents); selected = top = 0;
        }
    }
    free(items);
    return result;
}

static int wait_information_key(void) {
    for (;;) {
        if (isKeyPressed(KEY_NSPIRE_LEFT)) return -1;
        if (isKeyPressed(KEY_NSPIRE_RIGHT) || isKeyPressed(KEY_NSPIRE_TAB)) return 1;
        if (isKeyPressed(KEY_NSPIRE_ESC) || isKeyPressed(KEY_NSPIRE_MENU) ||
            isKeyPressed(KEY_NSPIRE_RET) || isKeyPressed(KEY_NSPIRE_ENTER) ||
            isKeyPressed(KEY_NSPIRE_CLICK)) return 0;
        msleep(10);
    }
}

static const char *const help_lines[][2] = {
    {"Arrows        Move cursor", "方向键　移动光标"},
    {"Shift+Up/Dn   Page up/down", "Shift+上下　翻页"},
    {"Ctrl+Left/Rt  Row start/end", "Ctrl+左右　行首/行尾"},
    {"Ctrl+Up/Down  Document start/end", "Ctrl+上下　文首/文尾"},
    {"Ctrl+Shift    Caps Lock", "Ctrl+Shift　大写锁定"},
    {"Ctrl x5       Sticky Keys", "Ctrl 连按5次　粘滞键"},
    {"Enter / Tab   New line / 4 spaces", "Enter / Tab　换行/4空格"},
    {"Del/Ctrl+Del  Backspace/Delete next", "Del/Ctrl+Del　删除前/后字"},
    {"Catalog/Trig/Var  Symbols", "Catalog/Trig/Var　插入符号"},
    {"Pi / Shift+Pi    pi / Pi", "Pi / Shift+Pi　π / Π"},
    {"x^2 / Shift+x^2  squared / root", "x^2 / Shift+x^2　平方/根号"},
    {"Shift+0..9    ) ! @ # $ % ^ & * (", "Shift+0..9　) ! @ # $ % ^ & * ("},
    {"Ctrl+N        Create file", "Ctrl+N　新建文件"},
    {"Ctrl+O        Open", "Ctrl+O　打开文件"},
    {"Ctrl+S        Save, return home", "Ctrl+S　保存后返回主页"},
    {"Ctrl+Shift+S  Save As, return home", "Ctrl+Shift+S　另存后返回主页"},
    {"Ctrl+R        Reload", "Ctrl+R　重新载入"},
    {"Ctrl+G        Go To Line", "Ctrl+G　跳转到行"},
    {"Flag          Next input method", "Flag　切换输入法"},
    {"Menu          Actions / Settings / Encoding", "Menu　操作/设置/编码"},
    {"Esc           Home; Esc at home exits", "Esc　返回主页；主页按Esc退出"},
};

static const char *const about_lines[][2] = {
    {"nEdit", "nEdit"},
    {"Native plain-text editor", "原生纯文本编辑器"},
    {"", ""},
    {"TI-Nspire CX / CX II", "TI-Nspire CX / CX II"},
    {"Built for Ndless", "基于 Ndless"},
    {"Version " NKITS_VERSION, "版本 " NKITS_VERSION},
    {NKITS_STAGE, NKITS_STAGE},
    {"Commit " NKITS_COMMIT, "提交 " NKITS_COMMIT},
    {"", ""},
    {"Copyright (c) 2026 Ziyang-Bai.", "版权所有 (c) 2026 Ziyang-Bai."},
    {"GNU GPL v3 licensed.", "采用 GNU GPL v3 许可。"},
    {"No warranty; see LICENSE.", "不提供担保；详见 LICENSE。"},
};

enum {
    HELP_PAGES = (sizeof(help_lines) / sizeof(help_lines[0]) + UI_VISIBLE_ROWS - 1) / UI_VISIBLE_ROWS,
    ABOUT_PAGES = (sizeof(about_lines) / sizeof(about_lines[0]) + UI_VISIBLE_ROWS - 1) / UI_VISIBLE_ROWS,
    INFORMATION_PAGES = HELP_PAGES + ABOUT_PAGES
};

static void draw_information_page(unsigned page) {
    bool about = page >= HELP_PAGES;
    const char *const (*lines)[2] = about ? about_lines : help_lines;
    size_t count = about ? sizeof(about_lines) / sizeof(about_lines[0])
                         : sizeof(help_lines) / sizeof(help_lines[0]);
    size_t index, start = (about ? page - HELP_PAGES : page) * UI_VISIBLE_ROWS;
    char title[64];
    snprintf(title, sizeof(title), "%s  %u/%u",
             about ? L("About nEdit", "关于 nEdit") : L("nEdit Help", "nEdit 帮助"),
             page + 1, INFORMATION_PAGES);
    begin_screen(title);
    for (index = start; index < count && index < start + UI_VISIBLE_ROWS; ++index)
        ui_draw_row_text(graphics, L(lines[index][0], lines[index][1]), 10,
                         UI_LIST_Y + (int)(index - start) * UI_ROW_HEIGHT,
                         300, Regular9, theme->fg);
    finish_screen(L("Left/Right pages  Enter/Esc back", "左右 翻页　Enter/Esc 返回"));
}

static void show_information(Ui *ui, bool about) {
    unsigned page = about ? HELP_PAGES : 0;
    if (!ui || !ui->initialized) return;
    wait_no_key_pressed();
    for (;;) {
        int direction;
        draw_information_page(page);
        direction = wait_information_key();
        wait_no_key_pressed();
        if (!direction) return;
        page = (page + (direction < 0 ? INFORMATION_PAGES - 1 : 1)) % INFORMATION_PAGES;
    }
}


char *ui_choose_file(Ui *ui, const char *initial_path, bool *create, bool home) {
    const char *items[] = {
        L("Browse files", "浏览文件"), L("Enter path", "输入路径"), L("Create file", "新建文件"), L("Help", "帮助"), L("About nEdit", "关于 nEdit"),
        L("Settings", "设置"), L("File associations", "文件关联"),
        home ? L("Exit nEdit", "退出 nEdit") : L("Cancel", "取消")
    };
    unsigned selected = 0;
    if (create) *create = false;
    for (;;) {
        char *path;
        int action;
        action = ui_menu(&canvas, L("nEdit - Open", "nEdit - 打开"), items, sizeof(items) / sizeof(items[0]), selected);
        if (action < 0) return NULL;
        selected = (unsigned)action++;
        if (action == 1) {
            path = browse_for_file(ui, initial_path);
            if (path) return path;
        } else if (action == 2) {
            path = ui_prompt(L("nEdit - Open", "nEdit - 打开"), L("File path", "文件路径"),
                             initial_path && initial_path[0] ? initial_path : get_documents_dir());
            if (path) return path;
        } else if (action == 3) {
            char suggested[NEDIT_PATH_MAX];
            snprintf(suggested, sizeof(suggested), "%s/new.txt", get_documents_dir());
            path = ui_prompt(L("nEdit - New File", "nEdit - 新建文件"), L("New file path", "新文件路径"), suggested);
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
        const char *label, *chinese;
        InputAction action;
    } items[] = {
        {"Insert symbol             Catalog", "插入符号　Catalog", INPUT_SYMBOLS},
        {"Save and return home      Ctrl+S", "保存并返回主页　Ctrl+S", INPUT_SAVE},
        {"Save As and return home", "另存为并返回主页", INPUT_SAVE_AS},
        {"Open file                 Ctrl+O", "打开文件　Ctrl+O", INPUT_OPEN},
        {"Create file               Ctrl+N", "新建文件　Ctrl+N", INPUT_NEW},
        {"Reload                    Ctrl+R", "重新载入　Ctrl+R", INPUT_RELOAD},
        {"Go To Line                Ctrl+G", "跳转到行　Ctrl+G", INPUT_GOTO},
        {"Delete next character     Ctrl+Del", "删除后一个字　Ctrl+Del", INPUT_DELETE},
        {"Document start            Ctrl+Up", "文首　Ctrl+上", INPUT_DOCUMENT_HOME},
        {"Document end              Ctrl+Down", "文尾　Ctrl+下", INPUT_DOCUMENT_END},
        {"Settings", "设置", INPUT_SETTINGS},
        {"Reopen with encoding", "按编码重新打开", INPUT_REOPEN_ENCODING},
        {"Convert and save encoding", "转换编码并保存", INPUT_SAVE_ENCODING},
        {"Help", "帮助", INPUT_NONE},
        {"About", "关于", INPUT_NONE},
        {"File associations", "文件关联", INPUT_NONE},
        {"Return home               Esc", "返回主页　Esc", INPUT_EXIT},
    };
    const char *labels[sizeof(items) / sizeof(items[0])];
    unsigned selected = 0, index;
    unsigned count = sizeof(items) / sizeof(items[0]);
    if (!ui || !ui->initialized) return INPUT_NONE;
    for (index = 0; index < count; ++index)
        labels[index] = L(items[index].label, items[index].chinese);
    for (;;) {
        int choice = ui_menu(&canvas, L("nEdit - Edit menu", "nEdit - 编辑菜单"), labels, count, selected);
        if (choice < 0) return INPUT_NONE;
        selected = (unsigned)choice;
        if (items[selected].action != INPUT_NONE) return items[selected].action;
        if (!strcmp(items[selected].label, "File associations")) association_show("txt");
        else show_information(ui, !strcmp(items[selected].label, "About"));
    }
}

static InputAction wait_symbol_key(void) {
    for (;;) {
        if (isKeyPressed(KEY_NSPIRE_LEFT)) return INPUT_LEFT;
        if (isKeyPressed(KEY_NSPIRE_RIGHT)) return INPUT_RIGHT;
        if (isKeyPressed(KEY_NSPIRE_UP)) return INPUT_UP;
        if (isKeyPressed(KEY_NSPIRE_DOWN)) return INPUT_DOWN;
        if (isKeyPressed(KEY_NSPIRE_TAB)) return INPUT_TAB;
        if (isKeyPressed(KEY_NSPIRE_RET) || isKeyPressed(KEY_NSPIRE_ENTER) ||
            isKeyPressed(KEY_NSPIRE_CLICK)) return INPUT_NEWLINE;
        if (isKeyPressed(KEY_NSPIRE_ESC) || isKeyPressed(KEY_NSPIRE_MENU)) return INPUT_EXIT;
        msleep(10);
    }
}

uint32_t ui_choose_symbol(Ui *ui) {
    static const char punctuation[] = "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
    const unsigned punctuation_count = sizeof(punctuation) - 1;
    const unsigned count = punctuation_count + sizeof(symbols) / sizeof(symbols[0]);
    unsigned selected = 0;
    if (!ui || !ui->initialized) return 0;
    for (;;) {
        unsigned index, start = selected / 24 * 24;
        InputAction key;
        char label[80];
        uint32_t value = selected < punctuation_count ? (uint8_t)punctuation[selected] :
                         symbols[selected - punctuation_count].value;
        snprintf(label, sizeof(label), L("Symbols  %u/%u", "符号　%u/%u"), selected / 24 + 1, (count + 23) / 24);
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
                 selected < punctuation_count ? L("Punctuation", "标点") : L(symbols[selected - punctuation_count].name,
                   symbols[selected - punctuation_count].chinese));
        ui_draw_row_text(graphics, label, 8, 188, 304, Regular9, theme->fg);
        finish_screen(L("Arrows choose  Tab page  Enter insert  Esc cancel", "方向键 选择　Tab 翻页　Enter 插入　Esc 取消"));
        key = wait_symbol_key();
        wait_no_key_pressed();
        switch (key) {
            case INPUT_LEFT: selected = selected ? selected - 1 : count - 1; break;
            case INPUT_RIGHT: selected = (selected + 1) % count; break;
            case INPUT_UP: selected = selected >= 6 ? selected - 6 : selected; break;
            case INPUT_DOWN: if (selected + 6 < count) selected += 6; break;
            case INPUT_TAB: selected = start + 24 < count ? start + 24 : 0; break;
            case INPUT_NEWLINE: return value;
            case INPUT_EXIT:
            case INPUT_MENU: return 0;
            default: break;
        }
    }
}
