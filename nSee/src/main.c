/* SPDX-License-Identifier: GPL-3.0-or-later
 * Viewing behavior derived from mViewer CX by Xavier Andréani, JayTe, Excale.
 * Copyright (c) 2026 Ziyang-Bai
 */
#include "image.h"
#include "common/ui.h"
#include "common/config_path.h"
#include "common/repeat.h"

#include <dirent.h>
#include <errno.h>
#include <libndls.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define L(en, zh, fr) ui_text(en, zh, fr)
#define PATH_SIZE 1024
#define VISIBLE_ROWS (UI_VISIBLE_ROWS - 1)
#define VIEW_TOP 30
#define VIEW_HEIGHT 178

typedef struct {
    char name[256];
    bool directory;
} Entry;

typedef struct {
    UiCanvas canvas;
    char documents[PATH_SIZE];
    char directory[PATH_SIZE];
    char last[PATH_SIZE];
    char config[PATH_SIZE];
    char program[256];
    Entry *entries;
    size_t count, selected, top;
    const char *folder_error;
} App;

typedef struct {
    /* Like mViewer, zoom is source pixels per screen pixel. */
    float zoom, x, y;
    bool fullscreen;
} View;

static const UiTheme *const theme = &ui_themes[0];
static const char title[] = "nSee";

static bool copy_path(char *out, const char *path) {
    size_t length = strlen(path);
    if (length >= PATH_SIZE) return false;
    memcpy(out, path, length + 1);
    return true;
}

static bool join_path(char *out, const char *directory, const char *name) {
    size_t a = strlen(directory), b = strlen(name);
    bool separator = a && directory[a - 1] != '/';
    if (a + separator + b >= PATH_SIZE) return false;
    memcpy(out, directory, a);
    if (separator) out[a++] = '/';
    memcpy(out + a, name, b + 1);
    return true;
}

static const char *base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static void normalize_path(char *path) {
    size_t read = 0, write = 1;
    while (path[read]) {
        size_t start, length;
        while (path[read] == '/') ++read;
        start = read;
        while (path[read] && path[read] != '/') ++read;
        length = read - start;
        if (!length || (length == 1 && path[start] == '.')) continue;
        if (length == 2 && path[start] == '.' && path[start + 1] == '.') {
            while (write > 1 && path[write - 1] != '/') --write;
            if (write > 1) --write;
        } else {
            if (write > 1) path[write++] = '/';
            memmove(path + write, path + start, length);
            write += length;
        }
    }
    path[0] = '/';
    path[write] = 0;
}

static bool image_name(const char *name) {
    static const char *const extensions[] = {"jpg", "jpeg", "png", "bmp", "dib"};
    size_t length = strlen(name), start;
    if (length >= 4 && !strcasecmp(name + length - 4, ".tns")) length -= 4;
    start = length;
    while (start && name[start - 1] != '.') --start;
    if (!start) return false;
    for (unsigned i = 0; i < sizeof(extensions) / sizeof(*extensions); ++i)
        if (strlen(extensions[i]) == length - start &&
            !strncasecmp(name + start, extensions[i], length - start)) return true;
    return false;
}

static int compare_entries(const void *a, const void *b) {
    const Entry *left = a, *right = b;
    int order;
    if (left->directory != right->directory) return right->directory - left->directory;
    order = strcasecmp(left->name, right->name);
    return order ? order : strcmp(left->name, right->name);
}

static bool has_parent(const App *app) {
    return strcmp(app->directory, app->documents) && strcmp(app->directory, "/");
}

static void load_directory(App *app) {
    DIR *directory;
    size_t capacity = 0;
    free(app->entries);
    app->entries = NULL;
    app->count = app->selected = app->top = 0;
    app->folder_error = NULL;
    directory = opendir(app->directory);
    if (!directory) {
        app->folder_error = L("Cannot open folder.", "无法打开文件夹。", "Impossible d'ouvrir le dossier.");
        return;
    }
    for (;;) {
        struct dirent *item;
        struct stat st;
        char path[PATH_SIZE];
        errno = 0;
        item = readdir(directory);
        if (!item) {
            if (errno) app->folder_error = L("Cannot read folder.", "无法读取文件夹。", "Impossible de lire le dossier.");
            break;
        }
        if (!strcmp(item->d_name, ".") || !strcmp(item->d_name, "..")) continue;
        if (strlen(item->d_name) >= sizeof(app->entries[0].name) ||
            !join_path(path, app->directory, item->d_name)) {
            app->folder_error = L("Some paths are too long.", "部分路径过长。", "Certains chemins sont trop longs.");
            continue;
        }
        if (stat(path, &st)) continue;
        if (!S_ISDIR(st.st_mode) && !(S_ISREG(st.st_mode) && image_name(item->d_name))) continue;
        if (app->count == capacity) {
            size_t next_capacity = capacity ? capacity * 2 : 32;
            Entry *next = next_capacity > capacity && next_capacity <= SIZE_MAX / sizeof(*next) ?
                realloc(app->entries, next_capacity * sizeof(*next)) : NULL;
            if (!next) {
                app->folder_error = L("Not enough memory to list folder.", "内存不足，无法列出文件夹。", "Mémoire insuffisante pour le dossier.");
                break;
            }
            app->entries = next;
            capacity = next_capacity;
        }
        strcpy(app->entries[app->count].name, item->d_name);
        app->entries[app->count++].directory = S_ISDIR(st.st_mode);
    }
    closedir(directory);
    if (app->count > 1) qsort(app->entries, app->count, sizeof(*app->entries), compare_entries);
}

static void present(App *app) {
    lcd_blit(ui_canvas_pixels(&app->canvas), SCR_320x240_565);
}

static void page(App *app, const char *heading, const char *const *lines, unsigned count) {
    unsigned first = 0;
    KeyRepeat repeat = {0};
    wait_no_key_pressed();
    for (;;) {
        int y = UI_LIST_Y;
        unsigned skip = first, end = 0;
        bool more = false;
        ui_canvas_begin(&app->canvas);
        ui_draw_header(app->canvas.gc, theme, heading);
        int height = ui_line_height(app->canvas.gc, Regular10);
        int remaining = (UI_FOOTER_Y - UI_LIST_Y - 4) / height;
        while (end < count && remaining > 0) {
            unsigned rows = ui_draw_paragraph(app->canvas.gc, lines[end++], 8, y, 304,
                remaining * height, Regular10, theme->fg, skip);
            if (skip >= rows) { skip -= rows; continue; }
            unsigned shown = rows - skip;
            if (shown > (unsigned)remaining) shown = (unsigned)remaining;
            more = shown < rows - skip;
            skip = 0;
            y += (int)shown * height;
            remaining -= (int)shown;
        }
        more = more || end < count;
        ui_draw_footer(app->canvas.gc, theme,
            L("Up/Down: scroll Esc/Enter: back", "上下滚动 Esc/Enter 返回", "Haut/Bas : défiler Esc/Entrée : retour"));
        ui_canvas_end(&app->canvas);
        present(app);
        for (unsigned elapsed = 0; ; elapsed = 25) {
            if (isKeyPressed(KEY_NSPIRE_ESC) || isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_RET)) {
                wait_no_key_pressed();
                return;
            }
            int step = isKeyPressed(KEY_NSPIRE_DOWN) && more ? 1 : isKeyPressed(KEY_NSPIRE_UP) && first ? -1 : 0;
            if (key_repeat(&repeat, step, true, elapsed)) {
                first += step;
                break;
            }
            msleep(25);
        }
    }
}

static void notice(App *app, const char *message) {
    const char *lines[] = {message};
    page(app, title, lines, 1);
}

static const char *const help_lines[][3] = {
    {"Browser\tFiles and folders", "文件浏览\t文件和文件夹", "Navigation\tFichiers et dossiers"},
    {"Arrows / 8 / 2\tSelect item", "方向键 / 8 / 2\t选择项目", "Flèches / 8 / 2\tChoisir un élément"},
    {"Enter / click\tOpen file or folder", "Enter / 点击\t打开文件或文件夹", "Entrée / clic\tOuvrir fichier ou dossier"},
    {"Esc / Left\tParent folder / home", "Esc / 左\t上级目录／主页", "Échap / Gauche\tDossier parent / accueil"},
    {"R\tReload current folder", "R\t刷新当前文件夹", "R\tActualiser le dossier"},
    {"Image view\tMove and zoom", "看图\t移动和缩放", "Vue image\tDéplacement et zoom"},
    {"Arrows / 1-9\tPan image", "方向键 / 1-9\t平移图片", "Flèches / 1-9\tDéplacer l'image"},
    {"Hold 5 / click\tPan one page at a time", "按住 5 / 点击键\t整页移动", "Maintenir 5 / clic\tDéplacer d'une page"},
    {"Touchpad slide\tDrag image", "滑动触摸板\t拖动图片", "Glisser sur le pavé\tDéplacer l'image"},
    {"+ / -\tZoom", "+ / -\t缩放", "+ / -\tZoom"},
    {"Multiply / divide\tZoom", "乘 / 除\t缩放", "Multiplier / diviser\tZoom"},
    {"0\tFit to screen", "0\t适合屏幕", "0\tAjuster à l'écran"},
    {"Enter\tActual size", "Enter\t原始大小", "Entrée\tTaille réelle"},
    {"F\tToggle fullscreen", "F\t切换全屏", "F\tBasculer le plein écran"},
    {"(\tPrevious image in folder", "(\t本目录上一张", "(\tImage précédente du dossier"},
    {")\tNext image in folder", ")\t本目录下一张", ")\tImage suivante du dossier"},
    {"Esc\tReturn home", "Esc\t返回主页", "Échap\tRetour à l'accueil"},
    {"Documents: Esc\tExit nSee", "系统文档：Esc\t退出 nSee", "Documents : Échap\tQuitter nSee"},
    {"Menu\tActions, help and about", "Menu\t操作、帮助和关于", "Menu\tActions, aide et crédits"},
    {"Formats\tJPEG, PNG, BMP/DIB", "格式\tJPEG、PNG、BMP/DIB", "Formats\tJPEG, PNG, BMP/DIB"},
    {"Filenames\tNormal names accepted", "文件名\t支持普通文件名", "Noms de fichiers\tNoms normaux acceptés"},
    {".tns suffix\tAlso accepted", ".tns 后缀\t文件名可追加 .tns", "Suffixe .tns\tÉgalement accepté"},
    {"Last opened image\tRemembered", "上次打开的图片\t自动记忆", "Dernière image ouverte\tMémorisée"},
    {"Image viewer\tFrom mViewer CX", "看图功能\t源自 mViewer CX", "Affichage\tIssu de mViewer CX"},
    {"Copyright\t(c) 2013-2019", "版权所有\t(c) 2013–2019", "Copyright\t(c) 2013-2019"},
    {"Authors\tXavier Andréani", "作者\tXavier Andréani", "Auteurs\tXavier Andréani"},
    {"Authors\tJayTe, Excale", "作者\tJayTe、Excale", "Auteurs\tJayTe, Excale"}
};

static void information(bool about) {
    ui_information(title, L("Image viewer", "图片查看器", "Visionneuse d'images"),
                   help_lines, sizeof(help_lines) / sizeof(*help_lines),
                   "GPL-3.0-or-later", about);
}

static void register_extensions(App *app) {
    static const char *const extensions[] = {
        "jpg", "jpeg", "png", "bmp", "dib", "JPG", "JPEG", "PNG", "BMP", "DIB"
    };
    unsigned registered = 0;
    if (!app->program[0]) {
        notice(app, L("Cannot determine the program filename.", "无法确定程序文件名。", "Nom du programme indisponible."));
        return;
    }
    const char *items[] = {
        L("Register unassigned image types", "注册未关联的图片类型", "Associer les types non attribués"),
        L("Cancel", "取消", "Annuler")
    };
    if (ui_menu(&app->canvas, L("File associations", "文件关联", "Associations"), items, 2, 1) != 0) return;
    for (unsigned i = 0; i < sizeof(extensions) / sizeof(*extensions); ++i)
        cfg_register_fileext(extensions[i], app->program);
    cfg_open();
    for (unsigned i = 0; i < sizeof(extensions) / sizeof(*extensions); ++i) {
        char key[16];
        snprintf(key, sizeof(key), "ext.%s", extensions[i]);
        const char *value = cfg_get(key);
        if (value && !strcmp(value, app->program)) ++registered;
    }
    cfg_close();
    notice(app, registered == sizeof(extensions) / sizeof(*extensions) ?
        L("Image types are associated with nSee.", "图片类型已关联到 nSee。", "Les types d'images sont associés à nSee.") :
        L("Existing associations were kept. Some types could not be registered; check ndless.cfg.tns.",
          "已保留原有关联。部分类型未注册，请检查 ndless.cfg.tns。",
          "Associations existantes conservées. Certains types n'ont pas été associés ; vérifier ndless.cfg.tns."));
}

static void save_last(App *app, const char *path) {
    FILE *file;
    copy_path(app->last, path);
    if (!app->config[0]) return;
    file = fopen(app->config, "wb");
    if (!file) return;
    fwrite(path, 1, strlen(path), file);
    fclose(file);
}

static void load_last(App *app) {
    char legacy[PATH_SIZE];
    const char *documents = config_documents(app->documents);
    FILE *file;
    if (!join_path(legacy, documents, "nsee.cfg.tns") ||
        !config_path(app->config, sizeof(app->config), documents, "nsee.cfg.tns", legacy))
        return;
    file = fopen(app->config, "rb");
    if (file) {
        size_t length = fread(app->last, 1, sizeof(app->last) - 1, file);
        int extra = fgetc(file);
        if (ferror(file) || extra != EOF) app->last[0] = 0;
        else app->last[length] = 0;
        fclose(file);
    }
}

static float fit_zoom(const Image *image, const View *view) {
    float x = image->width / (float)UI_WIDTH;
    float y = image->height / (float)(view->fullscreen ? UI_HEIGHT : VIEW_HEIGHT);
    return x > y ? x : y;
}

static void clamp_view(const Image *image, View *view) {
    float half_width = UI_WIDTH * view->zoom * 0.5f;
    float half_height = (view->fullscreen ? UI_HEIGHT : VIEW_HEIGHT) * view->zoom * 0.5f;
    if (half_width * 2 >= image->width) view->x = image->width * 0.5f;
    else {
        if (view->x < half_width) view->x = half_width;
        if (view->x > image->width - half_width) view->x = image->width - half_width;
    }
    if (half_height * 2 >= image->height) view->y = image->height * 0.5f;
    else {
        if (view->y < half_height) view->y = half_height;
        if (view->y > image->height - half_height) view->y = image->height - half_height;
    }
}

static void zoom_view(const Image *image, View *view, float zoom) {
    float limit = fit_zoom(image, view) * 8;
    if (limit < 32) limit = 32;
    if (zoom < 0.03125f) zoom = 0.03125f;
    if (zoom > limit) zoom = limit;
    view->zoom = zoom;
    clamp_view(image, view);
}

static void draw_image(App *app, const Image *image, View *view, const char *path) {
    int columns[UI_WIDTH];
    int top = view->fullscreen ? 0 : VIEW_TOP;
    int height = view->fullscreen ? UI_HEIGHT : VIEW_HEIGHT;
    float left = view->x - UI_WIDTH * view->zoom * 0.5f;
    float upper = view->y - height * view->zoom * 0.5f;
    uint16_t *pixels;
    ui_canvas_begin(&app->canvas);
    if (!view->fullscreen) {
        char status[128];
        ui_draw_header(app->canvas.gc, theme, title);
        ui_fill(app->canvas.gc, 0, 0, UI_WIDTH, VIEW_TOP, theme->bg);
        ui_draw_row_text(app->canvas.gc, base_name(path), 8, 6, 304, Regular10, theme->fg);
        snprintf(status, sizeof(status), "%u%%  %d x %d  %s", (unsigned)(100.0f / view->zoom + 0.5f),
            image->width, image->height, L("Menu: actions", "Menu：操作", "Menu : actions"));
        ui_draw_footer(app->canvas.gc, theme, status);
    }
    ui_fill(app->canvas.gc, 0, top, UI_WIDTH, height, 0);
    ui_canvas_end(&app->canvas);
    /* Finish the GC's drawing before sampling the image into its RGB565 surface. */
    pixels = ui_canvas_pixels(&app->canvas);
    for (int x = 0; x < UI_WIDTH; ++x) {
        float source = left + (x + 0.5f) * view->zoom;
        columns[x] = source >= 0 && source < image->width ? (int)source : -1;
    }
    for (int y = 0; y < height; ++y) {
        float source = upper + (y + 0.5f) * view->zoom;
        if (source < 0 || source >= image->height) continue;
        const uint16_t *row = image->pixels + (size_t)(int)source * image->width;
        uint16_t *out = pixels + (top + y) * UI_WIDTH;
        for (int x = 0; x < UI_WIDTH; ++x)
            if (columns[x] >= 0) out[x] = row[columns[x]];
    }
    present(app);
}

enum { VIEW_CLOSE = 0, VIEW_BROWSER = 2, VIEW_ERROR };

static int view_menu(App *app, const Image *image, View *view) {
    unsigned selected = 8;
    for (;;) {
        const char *items[] = {
            L("Fit to screen", "适合屏幕", "Ajuster à l'écran"),
            L("Actual size (1:1)", "原始大小 (1:1)", "Taille réelle (1:1)"),
            L("Toggle fullscreen", "切换全屏", "Basculer plein écran"),
            L("Previous image", "上一张图片", "Image précédente"),
            L("Next image", "下一张图片", "Image suivante"),
            L("Help", "帮助", "Aide"),
            L("About", "关于", "À propos"),
            L("Back to browser", "返回浏览", "Retour aux dossiers"),
            L("Resume image", "继续看图", "Reprendre l'image")
        };
        int choice = ui_menu(&app->canvas, title, items, sizeof(items) / sizeof(*items), selected);
        if (choice >= 0) selected = choice;
        switch (choice) {
            case 0: view->zoom = fit_zoom(image, view); break;
            case 1: view->zoom = 1; break;
            case 2: view->fullscreen = !view->fullscreen; break;
            case 3: return -1;
            case 4: return 1;
            case 5: information(false); continue;
            case 6: information(true); continue;
            case 7: return VIEW_BROWSER;
        }
        clamp_view(image, view);
        return 0;
    }
}

static int view_image(App *app, const Image *image, const char *path, bool previous, bool next,
                      KeyRepeat *images) {
    View view = {1, image->width * 0.5f, image->height * 0.5f, false};
    KeyRepeat pages = {0};
    unsigned frames = 0;
    bool dirty = true;
    view.zoom = fit_zoom(image, &view);
    for (unsigned elapsed = 0; ; elapsed = 25) {
        if (dirty) { draw_image(app, image, &view, path); dirty = false; }
        if (isKeyPressed(KEY_NSPIRE_ESC)) { wait_no_key_pressed(); return VIEW_CLOSE; }
        int key = isKeyPressed(KEY_NSPIRE_LP) ? -1 : isKeyPressed(KEY_NSPIRE_RP) ? 1 : 0;
        int direction = key_repeat(images, key, true, elapsed) ? key : 0;
        if (isKeyPressed(KEY_NSPIRE_MENU)) {
            int result = view_menu(app, image, &view);
            *images = (KeyRepeat){0};
            if (result == VIEW_BROWSER) return VIEW_BROWSER;
            direction = result;
            dirty = true;
        } else if (isKeyPressed(KEY_NSPIRE_F)) {
            view.fullscreen = !view.fullscreen;
            clamp_view(image, &view);
            wait_no_key_pressed();
            dirty = true;
        } else if (isKeyPressed(KEY_NSPIRE_0) || isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_RET)) {
            view.zoom = isKeyPressed(KEY_NSPIRE_0) ? fit_zoom(image, &view) : 1;
            clamp_view(image, &view);
            wait_no_key_pressed();
            dirty = true;
        } else if (!direction) {
            float old_x = view.x, old_y = view.y, old_zoom = view.zoom;
            unsigned directions = 0;
            bool page_step = isKeyPressed(KEY_NSPIRE_5) || isKeyPressed(KEY_NSPIRE_CLICK);
            if (isKeyPressed(KEY_NSPIRE_UP) || isKeyPressed(KEY_NSPIRE_UPRIGHT) || isKeyPressed(KEY_NSPIRE_LEFTUP) ||
                isKeyPressed(KEY_NSPIRE_7) || isKeyPressed(KEY_NSPIRE_8) || isKeyPressed(KEY_NSPIRE_9)) directions |= 1;
            if (isKeyPressed(KEY_NSPIRE_DOWN) || isKeyPressed(KEY_NSPIRE_RIGHTDOWN) || isKeyPressed(KEY_NSPIRE_DOWNLEFT) ||
                isKeyPressed(KEY_NSPIRE_1) || isKeyPressed(KEY_NSPIRE_2) || isKeyPressed(KEY_NSPIRE_3)) directions |= 2;
            if (isKeyPressed(KEY_NSPIRE_LEFT) || isKeyPressed(KEY_NSPIRE_LEFTUP) || isKeyPressed(KEY_NSPIRE_DOWNLEFT) ||
                isKeyPressed(KEY_NSPIRE_1) || isKeyPressed(KEY_NSPIRE_4) || isKeyPressed(KEY_NSPIRE_7)) directions |= 4;
            if (isKeyPressed(KEY_NSPIRE_RIGHT) || isKeyPressed(KEY_NSPIRE_UPRIGHT) || isKeyPressed(KEY_NSPIRE_RIGHTDOWN) ||
                isKeyPressed(KEY_NSPIRE_3) || isKeyPressed(KEY_NSPIRE_6) || isKeyPressed(KEY_NSPIRE_9)) directions |= 8;
            if (directions) { if (frames < 32) ++frames; } else frames = 0;
            bool step = key_repeat(&pages, page_step ? directions : 0, true, elapsed);
            unsigned move = !page_step || step ? directions : 0;
            float dx = (page_step ? UI_WIDTH : 3 + frames / 4) * view.zoom;
            float dy = (page_step ? (view.fullscreen ? UI_HEIGHT : VIEW_HEIGHT) : 3 + frames / 4) * view.zoom;
            if (move & 1) view.y -= dy;
            if (move & 2) view.y += dy;
            if (move & 4) view.x -= dx;
            if (move & 8) view.x += dx;
            touchpad_report_t report = {0};
            if (!touchpad_scan(&report) && report.contact && !report.pressed) {
                view.x -= (int8_t)report.x_velocity * view.zoom * 3;
                view.y += (int8_t)report.y_velocity * view.zoom * 3;
            }
            if (isKeyPressed(KEY_NSPIRE_PLUS) || isKeyPressed(KEY_NSPIRE_MULTIPLY)) zoom_view(image, &view, view.zoom / 1.08f);
            else if (isKeyPressed(KEY_NSPIRE_MINUS) || isKeyPressed(KEY_NSPIRE_DIVIDE)) zoom_view(image, &view, view.zoom * 1.08f);
            clamp_view(image, &view);
            dirty = old_x != view.x || old_y != view.y || old_zoom != view.zoom;
            msleep(25);
            continue;
        }
        if (direction) {
            if ((direction < 0 && previous) || (direction > 0 && next)) return direction;
            notice(app, direction < 0 ?
                L("First image in this folder.", "已是本文件夹第一张。", "Première image de ce dossier.") :
                L("Last image in this folder.", "已是本文件夹最后一张。", "Dernière image de ce dossier."));
            dirty = true;
        }
        *images = pages = (KeyRepeat){0};
        frames = 0;
        msleep(25);
    }
}

static int open_image(App *app, const char *path, bool previous, bool next, KeyRepeat *images) {
    Image image = {0};
    const char *error = NULL;
    ui_canvas_begin(&app->canvas);
    ui_draw_header(app->canvas.gc, theme, title);
    ui_draw_wrapped(app->canvas.gc, L("Loading image...", "正在载入图片…", "Chargement de l'image…"), 8, 40, 304, Regular10, theme->fg);
    ui_canvas_end(&app->canvas);
    present(app);
    if (!image_load(&image, path, &error)) {
        if (error && !strcmp(error, "Not enough memory"))
            error = L("Not enough memory", "内存不足。", "Mémoire insuffisante.");
        else if (error && !strcmp(error, "Cannot open image"))
            error = L("Cannot open image", "无法打开图片。", "Impossible d'ouvrir l'image.");
        else if (error && !strcmp(error, "Invalid or truncated image"))
            error = L("Invalid or truncated image", "图片无效或不完整。", "Image invalide ou tronquée.");
        else if (error && !strcmp(error, "Unsupported image format"))
            error = L("Unsupported image format", "不支持的图片格式。", "Format d'image non pris en charge.");
        notice(app, error ? error : L("Cannot open image.", "无法打开图片。", "Impossible d'ouvrir l'image."));
        return VIEW_ERROR;
    }
    save_last(app, path);
    int direction = view_image(app, &image, path, previous, next, images);
    image_free(&image);
    return direction;
}

static void select_name(App *app, const char *name) {
    for (size_t i = 0; i < app->count; ++i)
        if (!strcmp(app->entries[i].name, name)) {
            app->selected = i + has_parent(app);
            app->top = app->selected >= VISIBLE_ROWS ? app->selected - VISIBLE_ROWS + 1 : 0;
            return;
        }
}

static int browse_images(App *app, size_t index) {
    KeyRepeat images = {0};
    for (;;) {
        char path[PATH_SIZE];
        if (!join_path(path, app->directory, app->entries[index].name)) {
            notice(app, L("Path is too long.", "路径过长。", "Chemin trop long."));
            return VIEW_ERROR;
        }
        app->selected = index + has_parent(app);
        bool previous = index && !app->entries[index - 1].directory;
        bool next = index + 1 < app->count;
        int direction = open_image(app, path, previous, next, &images);
        if (direction < 0) --index;
        else if (direction == 1) ++index;
        else return direction;
    }
}

static void go_parent(App *app) {
    char child[256];
    char *slash;
    if (!has_parent(app)) return;
    snprintf(child, sizeof(child), "%s", base_name(app->directory));
    slash = strrchr(app->directory, '/');
    if (slash == app->directory) app->directory[1] = 0;
    else if (slash) *slash = 0;
    load_directory(app);
    select_name(app, child);
}

static bool browser_menu(App *app) {
    unsigned selected = 5;
    for (;;) {
        const char *items[] = {
            L("Reload folder", "刷新文件夹", "Actualiser le dossier"),
            L("Help", "帮助", "Aide"),
            L("About", "关于", "À propos"),
            L("File associations", "文件关联", "Associations"),
            L("Home", "主页", "Accueil"),
            L("Back", "返回", "Retour")
        };
        int choice = ui_menu(&app->canvas, title, items, 6, selected);
        if (choice >= 0) selected = choice;
        switch (choice) {
            case 0: load_directory(app); break;
            case 1: information(false); continue;
            case 2: information(true); continue;
            case 3: register_extensions(app); continue;
            case 4: return false;
        }
        return true;
    }
}

static void browser(App *app) {
    KeyRepeat repeat = {0};
    wait_no_key_pressed();
    for (;;) {
        size_t parent = has_parent(app), count = app->count + parent;
        if (app->selected < app->top) app->top = app->selected;
        if (app->selected >= app->top + VISIBLE_ROWS) app->top = app->selected - VISIBLE_ROWS + 1;
        ui_canvas_begin(&app->canvas);
        ui_draw_header(app->canvas.gc, theme, title);
        ui_draw_row_text(app->canvas.gc, app->directory, 70, 6, 242, Regular10, theme->muted);
        for (size_t row = 0; row < VISIBLE_ROWS && app->top + row < count; ++row) {
            size_t item = app->top + row;
            if (parent && !item)
                ui_draw_file_row(app->canvas.gc, theme, UI_LIST_Y + row * UI_ROW_HEIGHT,
                    L("Parent folder", "上级文件夹", "Dossier parent"), true, item == app->selected);
            else {
                Entry *entry = &app->entries[item - parent];
                ui_draw_file_row(app->canvas.gc, theme, UI_LIST_Y + row * UI_ROW_HEIGHT,
                    entry->name, entry->directory, item == app->selected);
            }
        }
        if (!app->count && !app->folder_error)
            ui_draw_wrapped(app->canvas.gc, L("No images in this folder.", "此文件夹没有图片。", "Aucune image dans ce dossier."), 10, parent ? 55 : 35, 300, Regular10, theme->muted);
        if (app->folder_error)
            ui_draw_row_text(app->canvas.gc, app->folder_error, 8, UI_FOOTER_Y - UI_ROW_HEIGHT,
                UI_WIDTH - 16, Regular9, theme->accent);
        ui_draw_footer(app->canvas.gc, theme,
            L("Enter: open Esc: up Menu: actions", "Enter 打开 Esc 返回 Menu 操作", "Entrée : ouvrir Échap : retour Menu"));
        ui_canvas_end(&app->canvas);
        present(app);
        for (unsigned elapsed = 0; ; elapsed = 25) {
            if (isKeyPressed(KEY_NSPIRE_ESC) || isKeyPressed(KEY_NSPIRE_LEFT)) {
                repeat = (KeyRepeat){0};
                wait_no_key_pressed();
                if (!parent) return;
                go_parent(app);
                break;
            }
            if (isKeyPressed(KEY_NSPIRE_MENU)) {
                repeat = (KeyRepeat){0};
                if (!browser_menu(app)) return;
                break;
            }
            if (isKeyPressed(KEY_NSPIRE_R)) {
                repeat = (KeyRepeat){0};
                wait_no_key_pressed(); load_directory(app); break;
            }
            bool up = isKeyPressed(KEY_NSPIRE_UP) || isKeyPressed(KEY_NSPIRE_8);
            bool down = isKeyPressed(KEY_NSPIRE_DOWN) || isKeyPressed(KEY_NSPIRE_2);
            if (key_repeat(&repeat, up ? -1 : down ? 1 : 0, true, elapsed) && count) {
                app->selected = up ? (app->selected ? app->selected - 1 : count - 1) : (app->selected + 1) % count;
                break;
            }
            if ((isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_RET) || isKeyPressed(KEY_NSPIRE_CLICK) ||
                 isKeyPressed(KEY_NSPIRE_RIGHT) || isKeyPressed(KEY_NSPIRE_5)) && count) {
                repeat = (KeyRepeat){0};
                wait_no_key_pressed();
                if (parent && !app->selected) go_parent(app);
                else {
                    size_t index = app->selected - parent;
                    Entry *entry = &app->entries[index];
                    if (entry->directory) {
                        char path[PATH_SIZE];
                        if (join_path(path, app->directory, entry->name)) {
                            copy_path(app->directory, path);
                            load_directory(app);
                        } else notice(app, L("Path is too long.", "路径过长。", "Chemin trop long."));
                    } else if (browse_images(app, index) == VIEW_CLOSE) return;
                }
                break;
            }
            msleep(25);
        }
    }
}

static bool open_path(App *app, const char *path) {
    char absolute[PATH_SIZE], name[256];
    char *slash;
    int result;
    if (!(path[0] == '/' ? copy_path(absolute, path) : join_path(absolute, app->documents, path))) {
        notice(app, L("Path is too long.", "路径过长。", "Chemin trop long."));
        return false;
    }
    normalize_path(absolute);
    if (!image_name(absolute) || strlen(base_name(absolute)) >= sizeof(name)) {
        notice(app, L("Choose a JPEG, PNG or BMP/DIB image.", "请选择 JPEG、PNG 或 BMP/DIB 图片。", "Choisir une image JPEG, PNG ou BMP/DIB."));
        return false;
    }
    strcpy(name, base_name(absolute));
    copy_path(app->directory, absolute);
    slash = strrchr(app->directory, '/');
    if (slash == app->directory) app->directory[1] = 0;
    else *slash = 0;
    load_directory(app);
    select_name(app, name);
    if (app->selected >= (size_t)has_parent(app) &&
        app->selected - has_parent(app) < app->count &&
        !strcmp(app->entries[app->selected - has_parent(app)].name, name))
        result = browse_images(app, app->selected - has_parent(app));
    else result = open_image(app, absolute, false, false, &(KeyRepeat){0});
    if (result != VIEW_BROWSER) return false;
    browser(app);
    return true;
}

static void home(App *app) {
    unsigned selected = 0;
    for (;;) {
        const char *items[] = {
            L("Browse images", "浏览图片", "Parcourir les images"),
            L("Open last image", "打开上次图片", "Dernière image"),
            L("Help", "帮助", "Aide"),
            L("File associations", "文件关联", "Associations"),
            L("About", "关于", "À propos"),
            L("Exit", "退出", "Quitter")
        };
        int choice = ui_menu(&app->canvas, title, items, 6, selected);
        if (choice < 0 || choice == 5) return;
        selected = choice;
        switch (choice) {
            case 0:
                if (!app->directory[0]) {
                    copy_path(app->directory, app->documents);
                    load_directory(app);
                }
                browser(app);
                break;
            case 1:
                if (app->last[0]) {
                    char path[PATH_SIZE];
                    copy_path(path, app->last);
                    open_path(app, path);
                } else notice(app, L("No image has been opened yet.", "尚未打开过图片。", "Aucune image ouverte auparavant."));
                break;
            case 2: information(false); break;
            case 3: register_extensions(app); break;
            case 4: information(true); break;
        }
    }
}

int main(int argc, char *argv[]) {
    App app = {0};
    const char *documents;
    ui_language_init();
    if (nl_isstartup()) return 0;
    documents = get_documents_dir();
    if (!documents || !*documents || !copy_path(app.documents, documents)) return 1;
    normalize_path(app.documents);
    load_last(&app);
    if (argc > 0 && argv[0]) {
        const char *name = base_name(argv[0]);
        size_t length = strlen(name);
        if (length > 4 && !strcasecmp(name + length - 4, ".tns")) length -= 4;
        if (length && length < sizeof(app.program)) {
            memcpy(app.program, name, length);
            app.program[length] = 0;
        }
    }
    if (!lcd_init(SCR_320x240_565)) return 1;
    if (!ui_canvas_open(&app.canvas)) {
        lcd_init(SCR_TYPE_INVALID);
        show_msgbox(title, L("Cannot open display.", "无法打开显示界面。", "Affichage indisponible."));
        return 1;
    }
    bool show_home = true;
    if (argc > 1 && argv[1] && *argv[1]) {
        wait_no_key_pressed();
        show_home = open_path(&app, argv[1]);
    }
    if (show_home) home(&app);
    free(app.entries);
    ui_canvas_close(&app.canvas);
    wait_no_key_pressed();
    lcd_init(SCR_TYPE_INVALID);
    return 0;
}
