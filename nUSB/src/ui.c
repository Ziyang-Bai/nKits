#include "ui.h"
#include "language.h"
#include "text.h"
#include "common/draw.h"
#include "common/ui.h"
#include "nEdit/src/ime_ui.h"

#include <ngc.h>
#include <stdio.h>
#include <string.h>

#define LCD_CURSOR_CONTROL (*(volatile uint32_t *)0xc0000c00)
#define VIC_ENABLE (*(volatile uint32_t *)0xdc000010)
#define VIC_DISABLE (*(volatile uint32_t *)0xdc000014)
#define KEYPAD_IRQ (1u << 16)
#define LCD_IRQ (1u << 21)
#define UI_BLACK (ui_themes[0].fg)
#define UI_FONT Regular10
static int text_height;
#define L language_text

static Gc graphics;

static bool pause_refresh(Ui *ui) {
    uint32_t marker = *(volatile uint32_t *)0x10000020u;
    if (marker != 0x1042aee0u && marker != 0x10429ec0u) return true;

    /* OS 6.4's display driver: context literal and TMS_Control_Timer call.
       Resolve relocated data/code through the HAL shared by CAS and non-CAS. */
    if (*(const uint32_t *)0x10006c94u != 0xe59f406cu) return false;
    uint32_t slot = *(const uint32_t *)0x10006d08u;
    uint32_t call = *(const uint32_t *)0x10006e90u;
    if (slot < 0x10000000u || slot > 0x13fffffcu || (slot & 3) ||
        (call & 0xff000000u) != 0xeb000000u) return false;
    uint32_t context = *(const uint32_t *)(uintptr_t)slot;
    if (context < 0x10000000u || context > 0x13ffff7cu || (context & 3))
        return false;
    uint8_t *timer = (uint8_t *)(uintptr_t)context + 0x10;
    if (*(const uint32_t *)(timer + 0x0c) != 0x54494d45u ||
        memcmp(timer + 0x10, "DISPCPY", 8)) return false;
    uintptr_t control = 0x10006e98u + ((int32_t)(call << 8) >> 6);
    if (control < 0x10000000u || control >= 0x14000000u) return false;
    if (*(volatile uint8_t *)(timer + 0x20)) {
        ui->control_timer = (int (*)(void *, unsigned))control;
        if (ui->control_timer(timer, 4)) return false;
        ui->refresh_timer = timer;
    }
    return true;
}

void ui_present(Ui *ui) {
    if (ui && ui->foreground && (LCD_CURSOR_CONTROL & 1))
        LCD_CURSOR_CONTROL &= ~1u;
}

static void fill(int x, int y, int width, int height, int rgb) {
    ui_fill(graphics, x, y, width, height, rgb);
}

static unsigned scalar_width(uint32_t scalar) {
    int width;
    if (scalar <= 0xffff) width = gui_gc_getCharWidth(graphics, UI_FONT, (short)scalar);
    else {
        uint16_t pair[3];
        text_put_utf16(scalar, pair);
        pair[2] = 0;
        width = gui_gc_getStringWidth(graphics, UI_FONT, (char *)pair, 0, 2);
    }
    return width > 0 ? (unsigned)width : 0;
}


static void draw_text(int x, int y, const char *text, int foreground) {
    ui_draw_row_text(graphics, text, x, y - 4, UI_WIDTH - 8 - x, UI_FONT, foreground);
}

bool ui_init(Ui *ui) {
    /* lcd_init keeps CX II's panel conversion in dedicated VRAM. */
    if (!ui || !lcd_init(lcd_type() == SCR_320x240_4 ? SCR_320x240_4 : SCR_320x240_565))
        return false;
    if (!ui_canvas_open(&ui->canvas) || (is_cx2 && !pause_refresh(ui))) {
        ui_canvas_close(&ui->canvas);
        lcd_init(SCR_TYPE_INVALID);
        return false;
    }
    graphics = ui->canvas.gc;
    ui->initialized = true;
    if (is_cx2) {
        ui->foreground = true;
        ui->cursor_control = LCD_CURSOR_CONTROL;
        /* Keep USB/scheduler IRQs active while owning keys and display refresh. */
        ui->foreground_irqs = VIC_ENABLE & (KEYPAD_IRQ | LCD_IRQ);
        VIC_DISABLE = KEYPAD_IRQ | LCD_IRQ;
    }
    ui_present(ui);
    return true;
}

void ui_destroy(Ui *ui) {
    if (ui && ui->initialized) {
        ui_canvas_close(&ui->canvas);
        if (ui->foreground) {
            LCD_CURSOR_CONTROL = ui->cursor_control;
            VIC_ENABLE = ui->foreground_irqs;
            if (ui->refresh_timer) {
                ui->control_timer(ui->refresh_timer, 5);
                ui->refresh_timer = NULL;
            }
            ui->foreground = false;
        }
        lcd_init(SCR_TYPE_INVALID);
        graphics = NULL;
        ui->initialized = false;
    }
}

static void frame(const char *title) {
    ui_draw_header(graphics, &ui_themes[0], title);
    if (!text_height) text_height = ui_line_height(graphics, UI_FONT);
    gui_gc_setFont(graphics, UI_FONT);
}

static void finish(Ui *ui) {
    ui_canvas_end(&ui->canvas);
    lcd_blit(ui_canvas_pixels(&ui->canvas), SCR_320x240_565);
    ui_present(ui);
}

typedef struct {
    unsigned line, scroll;
} TextPage;

static void page_text(TextPage *page, const char *text) {
    unsigned rows = (UI_FOOTER_Y - UI_LIST_Y) / text_height;
    unsigned first, offset;
    int y;
    if (page->line >= page->scroll + rows) return;
    first = page->scroll > page->line ? page->scroll - page->line : 0;
    offset = page->line > page->scroll ? page->line - page->scroll : 0;
    y = UI_LIST_Y + (int)offset * text_height;
    page->line += ui_draw_paragraph(graphics, text, 8, y, 304,
                                    UI_FOOTER_Y - y, UI_FONT, UI_BLACK, first);
}

void ui_draw_error(Ui *ui, const char *message) {
    TextPage page = {0, 0};
    if (!ui || !ui->initialized) return;
    ui_canvas_begin(&ui->canvas);
    frame("nUSB");
    page_text(&page, L(message));
    ui_draw_footer(graphics, &ui_themes[0], L("Esc: Exit"));
    finish(ui);
}

static void information(const App *app) {
    unsigned count = LANGUAGE_HELP_COUNT;
    unsigned page = app->information_page;
    page %= ui_information_pages(count);
    ui_information_draw(graphics, (UiLanguage)language_current(), "nUSB",
                        L("FAT32 / exFAT file manager and OS folder"),
                        language_help, count, "GPL-3.0-or-later", page);
}

static void menu_row(unsigned row, unsigned selected, const char *text) {
    ui_draw_row(graphics, &ui_themes[0], UI_LIST_Y + row * UI_ROW_HEIGHT,
                text, row == selected);
}

static void language_view(const App *app) {
    unsigned i;
    frame(L("nUSB - Language"));
    for (i = 0; i < LANGUAGE_COUNT; ++i)
        ui_draw_checkbox(graphics, &ui_themes[0], UI_LIST_Y + i * UI_ROW_HEIGHT,
                         language_name((Language)i), i == (unsigned)language_current(),
                         i == app->menu_selected);
    if (app->language_status)
        ui_draw_paragraph(graphics, L(app->language_status > 0 ? "Language saved" :
                          "Language changed; setting not saved"), 8, 136, 304,
                          UI_FOOTER_Y - 136, UI_FONT, UI_BLACK, 0);
    ui_draw_footer(graphics, &ui_themes[0], L("Enter: Apply   Esc: Back"));
}

static void details(const App *app) {
    const FsEntry *entry = &app->browser.entries[app->browser.selected];
    TextPage page = {0, app->detail_scroll};
    char text[128], size[21];
    StorageLocation location;
    frame(L("nUSB - Details"));
    snprintf(size, sizeof(size), "%llu", (unsigned long long)entry->size);
    snprintf(text, sizeof(text), "%s, %s, %s",
        app->browser.kind == STORAGE_USB ? "USB" : L("Internal"),
        app->detail_limits.format == FS_FORMAT_EXFAT ? "exFAT" :
        app->detail_limits.format == FS_FORMAT_FAT32 ? "FAT32" : L("Documents"),
        L(app->detail_limits.writable ? "writable" : "read-only"));
    page_text(&page, text);
    page_text(&page, L(entry->is_directory ? "Directory" : "File size (bytes):"));
    if (!entry->is_directory) page_text(&page, size);
    if (app->detail_limits.dirty || app->detail_limits.media_failure)
        page_text(&page, L("Check this volume on a computer before writing."));
    if (entry->size > INT32_MAX && !entry->is_directory)
        page_text(&page, L("Use nUSB for files larger than 2 GiB"));
    page_text(&page, L("Original name:"));
    page_text(&page, entry->name);
    page_text(&page, L("Original path:"));
    if (browser_selection(&app->browser, &location) == FS_OK)
        page_text(&page, location.path);
    if (app->browser.kind == STORAGE_USB) {
        page_text(&page, L("System entry path (after exiting nUSB):"));
        page_text(&page, app->portal_result == FS_OK ? app->portal_path :
                  L(app_result_message(app->portal_result)));
        page_text(&page, L("Tokens expire on media change or foreground access."));
    }
    ui_draw_footer(graphics, &ui_themes[0], L("Up/Down: Scroll   Esc / Enter: Back"));
}

static unsigned percentage(uint64_t done, uint64_t total) {
    unsigned low = 0, high = 100;
    uint64_t quotient, remainder;
    if (!total) return 0;
    if (done >= total) return 100;
    quotient = total / 100;
    remainder = total % 100;
    while (low < high) {
        unsigned middle = (low + high + 1) / 2;
        uint64_t threshold = quotient * middle + (remainder * middle + 99) / 100;
        if (done >= threshold) low = middle;
        else high = middle - 1;
    }
    return low;
}

static void format_size(char size[16], uint64_t value) {
    const char *suffix[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
    unsigned unit = 0, fraction = 0;
    while (value >= 1024 && unit < 6) {
        fraction = value % 1024 * 10 / 1024;
        value /= 1024;
        ++unit;
    }
    if (fraction && value < 100)
        snprintf(size, 16, "%u.%u%s", (unsigned)value, fraction, suffix[unit]);
    else snprintf(size, 16, "%u%s", (unsigned)value, suffix[unit]);
}

static void job_view(const App *app) {
    const FileJobStatus *status = fileops_status(app->job);
    static const char *phases[] = {
        "Scanning", "Copying", "Finishing", "Removing source", "Deleting",
        "Conflict", "Cancelling", "Result"
    };
    TextPage page = {0, app->detail_scroll};
    char text[160];
    frame(L(app->view == APP_RESULT ? "nUSB - Result" : "nUSB - File operation"));
    page_text(&page, L(app->paused ? "Paused" : phases[status->phase]));
    if (app->batch.count) {
        snprintf(text, sizeof(text), "%lu / %lu", (unsigned long)app->batch_index + 1,
                 (unsigned long)app->batch.count);
        page_text(&page, text);
    }
    if (app->view == APP_RESULT) page_text(&page, L(app_result_message(status->result)));
    snprintf(text, sizeof(text), L("%llu / %llu bytes (%u%%)"),
        (unsigned long long)status->bytes_done, (unsigned long long)status->bytes_total,
        percentage(status->bytes_done, status->bytes_total));
    page_text(&page, text);
    uint32_t elapsed = app->now - app->started;
    if (status->phase == FILE_COPYING && !app->paused && elapsed &&
        status->bytes_done > app->bytes_at_start) {
        uint64_t rate = (status->bytes_done - app->bytes_at_start) / elapsed;
        if (rate) {
            char speed[16];
            uint64_t left = status->bytes_total - status->bytes_done;
            format_size(speed, rate);
            snprintf(text, sizeof(text), L("%s/s   %llu s remaining"), speed,
                     (unsigned long long)(left / rate + (left % rate != 0)));
            page_text(&page, text);
        }
    }
    snprintf(text, sizeof(text), L("Scanned: %llu   Copied: %llu"),
        (unsigned long long)status->items_total, (unsigned long long)status->copied);
    page_text(&page, text);
    snprintf(text, sizeof(text), L("Skipped: %llu   Deleted: %llu"),
        (unsigned long long)status->skipped, (unsigned long long)status->deleted);
    page_text(&page, text);
    if (status->cancel_requested && status->phase != FILE_RESULT)
        page_text(&page, L("Cancel requested; finishing current I/O"));
    if (status->failure_path[0]) {
        page_text(&page, L("First failure:"));
        page_text(&page, status->failure_path);
    }
    if (status->temporary_path[0]) {
        page_text(&page, L("Unpublished temporary file:"));
        page_text(&page, status->temporary_path);
    }
    if (status->backup_path[0]) {
        page_text(&page, L("Backup:"));
        page_text(&page, status->backup_path);
    }
    page_text(&page, L("Source:"));
    page_text(&page, status->source.path);
    if (app->operation != FILE_DELETE) {
        page_text(&page, L("Destination:"));
        page_text(&page, status->destination.path);
    }
    ui_draw_footer(graphics, &ui_themes[0], L(app->view == APP_RESULT ?
        "Up/Down: Scroll   Enter: Acknowledge" : "Space: Pause / Resume   Esc: Cancel"));
}

static void editor_view(const App *app) {
    char text[768];
    unsigned cursor;
    frame(L(app->edit == EDIT_SEARCH ? "Search" :
            app->edit == EDIT_FOLDER ? "nUSB - New folder" : "nUSB - Choose name"));
    name_editor_view(&app->editor, text, sizeof(text), 303, scalar_width, &cursor);
    draw_text(8, 60, text, UI_BLACK);
    fill(8 + cursor, 76, 6, 1, UI_BLACK);
    if (app->editor.hex_mode) {
        snprintf(text, sizeof(text), "U+%s_", app->editor.hex);
        draw_text(2, 88, text, UI_BLACK);
        ui_draw_paragraph(graphics, L("1-6 hex digits; Enter inserts; Esc returns"),
                          8, 100, 304, 40, UI_FONT, UI_BLACK, 0);
    }
    ui_draw_paragraph(graphics, L(app->editor.error), 8, 140, 304, 38,
                      UI_FONT, UI_BLACK, 0);
    snprintf(text, sizeof(text), "U+%04lX   UTF-16: %u/255",
        (unsigned long)name_editor_scalar(&app->editor),
        (unsigned)name_editor_units(&app->editor));
    draw_text(2, 181, text, UI_BLACK);
    ui_draw_row_text(graphics, L("Flag: Pinyin   Ctrl+Del: Backspace"), 8, 196,
                     304, Regular9, ui_themes[0].muted);
    ui_draw_footer(graphics, &ui_themes[0], L("Catalog: U+  Enter: Accept  Esc: Cancel"));
}

static void preview_view(const App *app) {
    char line[64];
    snprintf(line, sizeof(line), "nUSB - 0x%llX", (unsigned long long)app->preview_offset);
    frame(line);
    for (unsigned i = 0; i < app->preview_count; i += PREVIEW_COLUMNS) {
        unsigned j;
        int y = UI_LIST_Y + (i / PREVIEW_COLUMNS) * UI_ROW_HEIGHT;
        for (j = 0; j < PREVIEW_COLUMNS && i + j < app->preview_count; ++j) {
            unsigned byte = app->preview[i + j];
            snprintf(line, sizeof(line), "%02X", byte);
            ui_draw_row_text(graphics, line, 8 + j * 25, y, 24, UI_FONT, UI_BLACK);
            line[0] = byte >= 32 && byte <= 126 ? (char)byte : '.';
            line[1] = 0;
            ui_draw_row_text(graphics, line, 214 + j * 12, y, 12, UI_FONT, UI_BLACK);
        }
    }
    ui_draw_footer(graphics, &ui_themes[0], L("Up/Down: Page   Ctrl+Right: End   Esc"));
}

static void trash_view(const App *app) {
    frame(L("Trash"));
    size_t first = app->trash_index / UI_VISIBLE_ROWS * UI_VISIBLE_ROWS;
    for (size_t i = first; i < app->trash.count && i < first + UI_VISIBLE_ROWS; ++i)
        menu_row(i - first, app->trash_index - first, app->trash.items[i].original);
    ui_draw_footer(graphics, &ui_themes[0], L("Enter: Restore   Del: Delete   Esc: Back"));
}

static void conflict_view(const App *app) {
    const FileJobStatus *status = fileops_status(app->job);
    static const char *const choices[] = {
        [FILE_SKIP] = "Skip (keep existing target)", [FILE_RENAME_ITEM] = "Choose another name",
        [FILE_CANCEL] = "Cancel operation", [FILE_OVERWRITE] = "Overwrite",
        [FILE_RESUME] = "Resume", [FILE_RESTORE_BACKUP] = "Restore backup"
    };
    FileDecision decisions[6];
    unsigned count = app_conflicts(status, decisions);
    frame(L(status->can_resume || status->can_restore ? "Resume" : "nUSB - Destination exists"));
    for (unsigned i = 0; i < count; ++i) {
        const char *label = L(choices[decisions[i]]);
        char text[64];
        if (decisions[i] == FILE_RESUME && status->resume_bytes) {
            char size[16];
            format_size(size, status->resume_bytes);
            snprintf(text, sizeof(text), "%s (%s)", label, size);
            label = text;
        }
        menu_row(i, app->menu_selected, label);
    }
    int y = UI_LIST_Y + count * UI_ROW_HEIGHT;
    if (status->can_restore || status->temporary_path[0]) {
        ui_draw_row_text(graphics, status->can_restore ? status->backup_path : status->temporary_path,
                         8, y, 304, UI_FONT, UI_BLACK);
        y += UI_ROW_HEIGHT;
    }
    ui_draw_paragraph(graphics, status->destination.path, 8, y, 304,
                      UI_FOOTER_Y - y, UI_FONT, UI_BLACK, 0);
    ui_draw_footer(graphics, &ui_themes[0], L("Enter: Choose   Esc: Cancel operation"));
}

void ui_draw(Ui *ui, const App *app) {
    const Browser *browser = &app->browser;
    char size[16];
    unsigned i;
    if (!ui || !ui->initialized) return;
    ui_canvas_begin(&ui->canvas);
    if (app->view == APP_HOME) {
        const char *items[] = {
            ui_text_for((UiLanguage)language_current(), "USB files", "USB 文件", "Fichiers USB"),
            ui_text_for((UiLanguage)language_current(), "Internal files", "内部文件", "Fichiers internes"),
            L("Help"), L("About"), L("Language"), L("Exit")
        };
        frame("nUSB");
        for (i = 0; i < sizeof(items) / sizeof(*items); ++i)
            menu_row(i, app->home_selected, items[i]);
        ui_draw_footer(graphics, &ui_themes[0],
            ui_text_for((UiLanguage)language_current(), "Enter: Open   Esc: Exit",
                        "Enter: 打开   Esc: 退出", "Entrée : ouvrir   Échap : quitter"));
    } else if (app->view == APP_HELP || app->view == APP_ABOUT) information(app);
    else if (app->view == APP_LANGUAGE) language_view(app);
    else if (app->view == APP_EDITOR) {
        editor_view(app);
        if (ui->composition) ime_ui_draw(graphics, ui->composition);
    } else if (app->view == APP_PREVIEW) preview_view(app);
    else if (app->view == APP_TRASH) trash_view(app);
    else if (app->view == APP_SPACE) {
        char text[64];
        frame(L("Storage space"));
        format_size(size, app->total);
        snprintf(text, sizeof(text), "%s: %s", L("Total"), size);
        menu_row(0, 2, text);
        format_size(size, app->available);
        snprintf(text, sizeof(text), "%s: %s", L("Available"), size);
        menu_row(1, 2, text);
        ui_draw_footer(graphics, &ui_themes[0], L("Esc: Back"));
    } else if (app->view == APP_SORT || app->view == APP_OPEN_WITH) {
        static const char *const sorts[] = {
            "Disk order", "Name A-Z", "Name Z-A", "Smallest first", "Largest first",
            "Oldest first", "Newest first"
        };
        static const char *const apps[] = {"nEdit", "nHex", "nSee", "nTexts", "Hex preview"};
        bool sort = app->view == APP_SORT;
        frame(L(sort ? "Sort" : "Open with"));
        for (i = 0; i < (sort ? BROWSER_MTIME_DESC + 1u : OPEN_COUNT); ++i)
            menu_row(i, app->menu_selected, L(sort ? sorts[i] : apps[i]));
        ui_draw_footer(graphics, &ui_themes[0], L("Enter: Choose   Esc: Cancel"));
    }
    else if (app->view == APP_DETAILS) details(app);
    else if (app->view == APP_JOB || app->view == APP_RESULT) job_view(app);
    else if (app->view == APP_CONFLICT) conflict_view(app);
    else if (app->view == APP_REPAIR) {
        frame(L("Check USB space accounting"));
        menu_row(0, app->menu_selected, L("Cancel"));
        menu_row(1, app->menu_selected, L("Back up and repair"));
        ui_draw_paragraph(graphics, L("Space count mismatch. Save the original sector in Documents before updating it."),
                          8, 88, 304, 120, UI_FONT, UI_BLACK, 0);
        ui_draw_footer(graphics, &ui_themes[0], L("Enter: Choose   Esc: Cancel"));
    } else if (app->view == APP_DELETE_CONFIRM || app->view == APP_TRASHING) {
        const char *name = app->purge ? app->trash.items[app->trash_index].original :
                           strrchr(app->source.path, '/') + 1;
        char text[64];
        bool moving = app->view == APP_TRASHING;
        frame(L(moving ? "Move to trash" : "Delete"));
        if (app->batch.count) {
            snprintf(text, sizeof(text), "%lu / %lu", (unsigned long)app->batch_index + 1,
                     (unsigned long)app->batch.count);
            name = text;
        }
        if (!moving) {
            menu_row(0, app->menu_selected, L("Cancel"));
            if (!app->purge) menu_row(1, app->menu_selected, L("Move to trash"));
            menu_row(app->purge ? 1 : 2, app->menu_selected, L("Delete permanently"));
        }
        ui_draw_paragraph(graphics, name, 8, 100, 304, 110, UI_FONT, UI_BLACK, 0);
        ui_draw_footer(graphics, &ui_themes[0], L(moving ? "Esc: Request cancellation" :
                                                        "Enter: Choose   Esc: Cancel"));
    } else {
        bool picker = app->view == APP_PICKER || app->view == APP_PICKER_MENU;
        char title[BROWSER_PATH_MAX + 64];
        if (app->view == APP_MENU || app->view == APP_PICKER_MENU) {
            frame(L(picker ? "nUSB - Destination folder" : "nUSB - Menu"));
        } else {
            if (browser->marks.count)
                snprintf(title, sizeof(title), "[%lu] %s", (unsigned long)browser->marks.count, browser->path);
            else if (browser->filter[0])
                snprintf(title, sizeof(title), "%s: %s", L("Search"), browser->filter);
            else snprintf(title, sizeof(title), "%s - %s: %s",
                          picker ? L("nUSB - Destination folder") : "nUSB",
                          browser->kind == STORAGE_USB ? "USB" : L("Internal"), browser->path);
            frame(title);
        }
        if (app->view == APP_MENU) {
            static const char *const items[MENU_COUNT] = {
                "Copy", "Move", "Rename", "Delete", "New folder", "Search", "Sort",
                "Select all", "Invert selection", "Trash", "Undo delete", "Storage space",
                "Check USB space accounting", "Eject USB", "Storage", "Refresh", "Help", "About", "Language", "Exit"
            };
            unsigned first = app->menu_selected >= UI_VISIBLE_ROWS ?
                             app->menu_selected - UI_VISIBLE_ROWS + 1 : 0;
            for (i = first; i < sizeof(items) / sizeof(items[0]) && i < first + UI_VISIBLE_ROWS; ++i)
                menu_row(i - first, app->menu_selected - first, L(items[i]));
        } else if (app->view == APP_PICKER_MENU) {
            menu_row(0, app->menu_selected, L("New folder"));
            menu_row(1, app->menu_selected, L("Cancel destination selection"));
        } else if (app->state == APP_LIST || (app->state == APP_ERROR && browser->count)) {
            for (i = 0; i < browser->count; ++i) {
                const FsEntry *entry = &browser->entries[i];
                uint16_t units[16];
                unsigned size_width;
                int fg = i == browser->selected ? ui_themes[0].highlight_fg : UI_BLACK;
                int y = UI_LIST_Y + i * UI_ROW_HEIGHT;
                if (entry->is_directory) strcpy(size, L("<DIR>"));
                else format_size(size, entry->size);
                int count = ui_utf8_to_u16(size, units, sizeof(units) / sizeof(units[0]));
                size_width = gui_gc_getStringWidth(graphics, UI_FONT, (char *)units, 0, count);
                ui_draw_row(graphics, &ui_themes[0], y, "", i == browser->selected);
                if (browser_marked(browser, i)) ui_draw_row_text(graphics, "[x]", 8, y, 30, UI_FONT, fg);
                else if (entry->is_directory) ui_draw_folder_icon(graphics, 10, y + 1, fg);
                ui_draw_row_text(graphics, entry->name, 40, y, 265 - size_width, UI_FONT, fg);
                ui_draw_row_text(graphics, size, 312 - size_width, y, size_width, UI_FONT, fg);
            }
            if (!browser->count) draw_text(8, UI_LIST_Y + 4,
                                          L(browser->filter[0] ? "No matches" : "Empty directory"), UI_BLACK);
        } else {
            TextPage page = {0, 0};
            page_text(&page, L(app->message));
        }
        const char *footer;
        if (app->view == APP_MENU || app->view == APP_PICKER_MENU)
            footer = "Enter: Choose   Esc: Cancel";
        else if (app->state != APP_LIST && !browser->count) footer = "Esc: Back";
        else if (app->message[0] && strcmp(app->message, "Empty directory")) footer = app->message;
        else footer = picker ? "U: Use this folder   S: Switch storage   Menu" :
                               "Space: Select   Enter: Open   Menu";
        ui_draw_footer(graphics, &ui_themes[0], L(footer));
    }
    finish(ui);
}
