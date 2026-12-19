#include "interface.h"
#include "app_language.h"
#include "app_log.h"
#include "app_strings.h"
#include "../common/repeat.h"
#include "../common/ui.h"
#include <errno.h>
#include <libndls.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    Gc gc;
    AppState *app;
    int app_ready;
    int fatal_active;
    int error_count;
    char where[64];
    char detail[192];
} DebugState;

static scr_type_t screen_type = SCR_320x240_565;
static DebugState debug_state;
int last_key_ctrl;

uint32_t app_locale;
static void wait_release(void);
static void debug_error_page(const char *title, const char *where, const char *detail, int fatal);

static unsigned draw_page(Gc gc, const UiTheme *t, const char *title, const char *text,
                          gui_gc_Font font, unsigned top) {
    int height = UI_FOOTER_Y - UI_LIST_Y - 6;
    gui_gc_begin(gc);
    ui_draw_header(gc, t, title);
    unsigned rows = (unsigned)ui_draw_paragraph(gc, text, 10, UI_LIST_Y, UI_WIDTH - 20,
                                               height, font, t->fg, top);
    unsigned visible = (unsigned)(height / ui_line_height(gc, font));
    return rows > visible ? rows - visible : 0;
}

void app_message(Gc gc, const AppState *app, const char *title, const char *msg) {
    const UiTheme *t = &ui_themes[app->theme];
    unsigned top = 0;
    wait_release();
    for (;;) {
        unsigned limit = draw_page(gc, t, title, msg, Regular10, top);
        ui_draw_footer(gc, t, limit ?
                       L("上下滚动 Enter/Esc返回", "Up/Down scroll Enter/Esc back", "Haut/Bas défiler Enter/Esc retour") :
                       TXT_ESC_OR_ENTER_BACK);
        ui_gc_finish(gc);
        gui_gc_blit_to_screen(gc);
        int key = wait_key(REPEAT_HORIZONTAL);
        if (key == 5 || key == 6) return;
        if ((key == 1 || key == 3) && top) --top;
        if ((key == 2 || key == 4) && top < limit) ++top;
    }
}

void debug_set_runtime(Gc gc, AppState *app, scr_type_t type) {
    screen_type = type;
    debug_state.gc = gc;
    debug_state.app = app;
    debug_state.app_ready = 1;
}

static void debug_format(char *out, size_t cap, const char *fmt, va_list ap) {
    if (!fmt || !cap) return;
    vsnprintf(out, cap, fmt, ap);
    out[cap - 1] = 0;
}

void debug_fail(const char *where, const char *fmt, ...) {
    va_list ap;
    debug_state.error_count++;
    snprintf(debug_state.where, sizeof(debug_state.where), "%s", where ? where : "unknown");
    va_start(ap, fmt);
    debug_format(debug_state.detail, sizeof(debug_state.detail), fmt, ap);
    va_end(ap);
    debug_error_page(L("未知错误", "Unexpected error", "Erreur inattendue"), debug_state.where, debug_state.detail, 0);
}

void debug_fail_errno(const char *where, const char *what) {
    char buf[192];
    snprintf(buf, sizeof(buf), "%s (errno=%d: %s)", what, errno, strerror(errno));
    debug_fail(where, "%s", buf);
}

static void debug_error_page(const char *title, const char *where, const char *detail, int fatal) {
    AppState fallback_app;
    AppState *app = debug_state.app_ready && debug_state.app ? debug_state.app : &fallback_app;
    const UiTheme *t;
    Gc gc = debug_state.gc;
    char head[64];
    char meta[96];
    char text[512];
    unsigned top = 0;
    if (!gc) return;
    if (app == &fallback_app) storage_app_defaults(&fallback_app);
    if (app->theme < 0 || app->theme > 2) app->theme = 0;
    t = &ui_themes[app->theme];
    snprintf(head, sizeof(head), "%s #%d", title, debug_state.error_count ? debug_state.error_count : 1);
    snprintf(meta, sizeof(meta), L("Ndless %u  HW subtype %u  lcd %d", "Ndless %u  HW subtype %u  lcd %d", "Ndless %u  mat. %u  écran %d"),
             nl_ndless_rev(), nl_hwsubtype(), (int)screen_type);
    snprintf(text, sizeof(text), "%s\n%s\n%s\n%s\n%s\n%s",
             fatal ? L("程序已进入致命错误处理", "Fatal error", "Erreur fatale") :
             L("程序捕获到错误", "An error occurred", "Une erreur est survenue"),
             L("位置:", "Where:", "Emplacement :"),
             where ? where : L("未知", "unknown", "inconnu"),
             L("详情:", "Details:", "Détails :"),
             detail ? detail : L("无", "none", "aucun"), meta);
    for (;;) {
        int key;
        unsigned limit = draw_page(gc, t, head, text, Regular10, top);
        ui_draw_footer(gc, t, fatal ? TXT_ESC_OR_ENTER_STAY :
                       L("上下滚动 Enter/Esc返回", "Up/Down scroll Enter/Esc back", "Haut/Bas défiler Enter/Esc retour"));
        ui_gc_finish(gc);
        gui_gc_blit_to_screen(gc);
        key = wait_key(0);
        if ((key == 5 || key == 6) && !fatal) return;
        if (key == 1 && top) --top;
        if (key == 2 && top < limit) ++top;
    }
}

static void debug_signal_handler(int sig) {
    const char *name = "SIGNAL";
    switch (sig) {
        case SIGSEGV: name = "SIGSEGV"; break;
        case SIGABRT: name = "SIGABRT"; break;
        case SIGBUS: name = "SIGBUS"; break;
        case SIGILL: name = "SIGILL"; break;
        case SIGFPE: name = "SIGFPE"; break;
        default: break;
    }
    if (debug_state.fatal_active) for (;;) msleep(1000);
    debug_state.fatal_active = 1;
    debug_state.error_count++;
    snprintf(debug_state.where, sizeof(debug_state.where), "signal:%s", name);
    snprintf(debug_state.detail, sizeof(debug_state.detail),
             L("捕获到运行时信号 %s (%d)", "Runtime signal %s (%d)", "Signal reçu %s (%d)"), name, sig);
    debug_error_page(L("致命错误", "Fatal error", "Erreur fatale"), debug_state.where, debug_state.detail, 1);
}

void debug_install_handlers(void) {
    signal(SIGSEGV, debug_signal_handler);
    signal(SIGABRT, debug_signal_handler);
    signal(SIGBUS, debug_signal_handler);
    signal(SIGILL, debug_signal_handler);
    signal(SIGFPE, debug_signal_handler);
}

static KeyRepeat repeat;

static void wait_release(void) {
    while (any_key_pressed()) msleep(20);
    repeat = (KeyRepeat){0};
}

static int pressed_key(void) {
    if (isKeyPressed(KEY_NSPIRE_UP)) return 1;
    if (isKeyPressed(KEY_NSPIRE_DOWN)) return 2;
    if (isKeyPressed(KEY_NSPIRE_LEFT)) return 3;
    if (isKeyPressed(KEY_NSPIRE_RIGHT)) return 4;
    if (isKeyPressed(KEY_NSPIRE_RET) || isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_CLICK)) return 5;
    if (isKeyPressed(KEY_NSPIRE_ESC)) return 6;
    if (isKeyPressed(KEY_NSPIRE_MENU)) return 7;
    if (isKeyPressed(KEY_NSPIRE_B)) return 8;
    if (isKeyPressed(KEY_NSPIRE_F)) return 9;
    if (isKeyPressed(KEY_NSPIRE_G)) return 10;
    if (isKeyPressed(KEY_NSPIRE_HOME)) return 11;
    if (isKeyPressed(KEY_NSPIRE_0)) return 12;
    if (isKeyPressed(KEY_NSPIRE_NEGATIVE) || isKeyPressed(KEY_NSPIRE_MINUS)) return 13;
    if (isKeyPressed(KEY_NSPIRE_H)) return 14;
    if (isKeyPressed(KEY_NSPIRE_1)) return 21;
    if (isKeyPressed(KEY_NSPIRE_2)) return 22;
    if (isKeyPressed(KEY_NSPIRE_3)) return 23;
    if (isKeyPressed(KEY_NSPIRE_4)) return 24;
    if (isKeyPressed(KEY_NSPIRE_5)) return 25;
    if (isKeyPressed(KEY_NSPIRE_6)) return 26;
    if (isKeyPressed(KEY_NSPIRE_7)) return 27;
    if (isKeyPressed(KEY_NSPIRE_8)) return 28;
    if (isKeyPressed(KEY_NSPIRE_9)) return 29;
    return 0;
}

int wait_key(int flags) {
    for (unsigned elapsed = 0; ; elapsed = 25) {
        last_key_ctrl = isKeyPressed(KEY_NSPIRE_CTRL);
        int key = pressed_key();
        int repeatable = !last_key_ctrl && key <= ((flags & REPEAT_HORIZONTAL) ? 4 : 2);
        if (key_repeat(&repeat, key, repeatable, elapsed)) {
            if (!repeatable) wait_release();
            return key;
        }
        if (!key && (flags & REPORT_RELEASE)) return 0;
        msleep(25);
    }
}

int choose_list_rows(Gc gc, AppState *app, const char *title, const char **items,
                            const uint16_t *first, size_t stride, int count, int zero_pick,
                            int *selection, int *scroll) {
    int sel = selection ? *selection : 0, top = scroll ? *scroll : 0;
    int key, result, visible = UI_VISIBLE_ROWS;
    const UiTheme *t = &ui_themes[app->theme];
    if (count <= 0) return -1;
    if (sel >= count) sel = count - 1;
    if (sel < 0) sel = 0;
    if (top > sel) top = sel;
    if (top + visible <= sel) top = sel - visible + 1;
    for (;;) {
        gui_gc_begin(gc);
        ui_draw_header(gc, t, title);
        for (int i = 0; i < visible && top + i < count; ++i) {
            int row = top + i;
            int y = UI_LIST_Y + i * UI_ROW_HEIGHT;
            if (items) ui_draw_row(gc, t, y, items[row], row == sel);
            else ui_draw_row_u16(gc, t, y, first + (size_t)row * stride, row == sel);
        }
        ui_draw_footer(gc, t, zero_pick >= 0 ?
                  L("0编码  上下滚动  Enter选择  Esc返回", "0 encoding  Up/Down  Enter open  Esc back", "0 encodage  Haut/Bas  Enter ouvrir  Esc retour") :
                  count > visible ? L("上下滚动  Enter选择  Esc返回", "Up/Down scroll  Enter open  Esc back", "Haut/Bas défiler  Enter ouvrir  Esc retour") :
                  TXT_FOOTER_LIST);
        ui_gc_finish(gc);
        gui_gc_blit_to_screen(gc);
        key = wait_key(0);
        if (key >= 21 && key <= 29) {
            int pick = key - 21;
            if (pick < count) { sel = result = pick; break; }
        }
        if (key == 12 && zero_pick >= 0) { sel = result = zero_pick; break; }
        if (key == 1) {
            sel = sel > 0 ? sel - 1 : count - 1;
            if (sel < top) top = sel;
            if (sel >= top + visible) top = sel - visible + 1;
        } else if (key == 2) {
            sel = sel + 1 < count ? sel + 1 : 0;
            if (sel >= top + visible) top = sel - visible + 1;
            if (sel < top) top = sel;
        } else if (key == 5) { result = sel; break; }
        else if (key == 6) { result = -1; break; }
    }
    if (selection) *selection = sel;
    if (scroll) *scroll = top;
    return result;
}

int choose_list(Gc gc, AppState *app, const char *title, const char **items, int count) {
    return choose_list_rows(gc, app, title, items, NULL, 0, count, -1, NULL, NULL);
}

int choose_u16_list(Gc gc, AppState *app, const char *title, const uint16_t *first,
                           size_t stride, int count) {
    return choose_list_rows(gc, app, title, NULL, first, stride, count, -1, NULL, NULL);
}

int request_u16_input(const char *title, const char *message, const uint16_t *initial,
                             uint16_t *out, size_t capacity) {
    return ui_input_u16(title, message, initial, out, capacity) && out[0];
}

static const char *const help_lines[][3] = {
    {"Home\tBooks and actions", "主页\t书籍及操作", "Accueil\tLivres et actions"},
    {"Up/Down\tSelect", "上下\t选择", "Haut/Bas\tChoisir"},
    {"Enter\tOpen book or action", "Enter\t打开书籍或操作", "Entrée\tOuvrir un livre ou une action"},
    {"Esc at home\tExit nTexts", "主页按 Esc\t退出 nTexts", "Échap à l'accueil\tQuitter nTexts"},
    {"0\tBrowse Documents", "0\t浏览 Documents", "0\tParcourir Documents"},
    {"(-)\tSettings", "(-)\t设置", "(-)\tRéglages"},
    {"H\tShortcut hints", "H\t快捷键提示", "H\tRaccourcis"},
    {"Browser\tFolders and files", "浏览\t目录与文件", "Dossiers\tDossiers et fichiers"},
    {"Up/Down\tSelect", "上下\t选择", "Haut/Bas\tChoisir"},
    {"Enter\tOpen", "Enter\t打开", "Entrée\tOuvrir"},
    {"Esc\tParent folder / Home", "Esc\t上级目录／主页", "Échap\tDossier parent / Accueil"},
    {"F\tFilter names", "F\t筛选文件名", "F\tFiltrer les noms"},
    {"0\tClear filter", "0\t清除筛选", "0\tEffacer le filtre"},
    {"Reading\tText navigation", "阅读\t文本导航", "Lecture\tNavigation du texte"},
    {"Left/Right\tTurn pages", "左右\t翻页", "Gauche/Droite\tChanger de page"},
    {"Up/Down\tMove by source lines", "上下\t按物理行移动", "Haut/Bas\tSe déplacer par ligne source"},
    {"Ctrl+Up/Down\tStart/end of text", "Ctrl+上/下\t文本开头／结尾", "Ctrl+Haut/Bas\tDébut/fin du texte"},
    {"Esc\tSave and return home", "Esc\t保存进度并回主页", "Échap\tEnregistrer et revenir à l'accueil"},
    {"Documents: Esc\tSave and exit nTexts", "系统文档：Esc\t保存进度并退出 nTexts", "Documents : Échap\tEnregistrer et quitter nTexts"},
    {"Menu\tReading actions / Settings", "Menu\t阅读操作／设置", "Menu\tActions de lecture / Réglages"},
    {"Reader Menu: 0\tBook encoding", "阅读 Menu：0\t单本编码", "Menu lecture : 0\tEncodage du livre"},
    {"Encodings\tAutomatic / UTF-8 / GB18030", "编码\t自动／UTF-8／GB18030", "Encodages\tAuto / UTF-8 / GB18030"},
    {"Encodings\tUTF-16 LE / BE", "编码\tUTF-16 LE／BE", "Encodages\tUTF-16 LE / BE"},
    {"F\tSearch text", "F\t搜索文本", "F\tRechercher du texte"},
    {"Search\tNavigate matches", "搜索\t浏览匹配结果", "Recherche\tParcourir les résultats"},
    {"Enter/Down\tNext match", "Enter/下\t下一处", "Entrée/Bas\tRésultat suivant"},
    {"Up\tPrevious match", "上\t上一处", "Haut\tRésultat précédent"},
    {"Menu\tRepeat search: same text", "Menu\t沿用搜索词继续查找", "Menu\tRelancer la même recherche"},
    {"Search direction\tForward / Backward", "查找方向\t向前／向后", "Sens de recherche\tAvant / Arrière"},
    {"Left/Right\tView highlights across pages", "左右\t翻页查看跨页高亮结果", "Gauche/Droite\tSurlignages entre les pages"},
    {"Bookmarks\tIn the reader", "书签\t阅读界面", "Signets\tPendant la lecture"},
    {"B\tBookmark this position", "B\t添加当前位置书签", "B\tAjouter un signet ici"},
    {"Menu\tGo to / Delete bookmarks", "Menu\t跳转／删除书签", "Menu\tRejoindre / Supprimer signets"},
    {"G\tGo to percent or page", "G\t跳转到百分比／页码", "G\tAller au pourcentage / page"},
    {"G\tGo to source line / chapter", "G\t跳转到物理行号／章节", "G\tAller à la ligne / au chapitre"},
    {"Ctrl+Left/Right\tPrevious/next chapter", "Ctrl+左/右\t上一章／下一章", "Ctrl+Gauche/Droite\tChapitre précédent/suivant"},
    {"Settings: 8\tChinese / English / French", "设置第 8 项\t中文／英语／法语", "Réglage 8\tChinois / anglais / français"},
    {"Chapter rules: *\tMany characters", "章节规则：*\t匹配多个字符", "Chapitres : *\tPlusieurs caractères"},
    {"Chapter rules: ?\tOne character", "章节规则：?\t匹配单个字符", "Chapitres : ?\tUn caractère"},
    {"H\tContext shortcuts", "H\t当前界面快捷键", "H\tRaccourcis du contexte"},
    {"H during search\tAlso shows shortcuts", "搜索中按 H\t同样可查看快捷键", "H en recherche\tAffiche aussi les raccourcis"},
    {"Auto hints\tOnce per context per launch", "自动提示\t每次启动每界面一次", "Aide auto\t1 fois/contexte/lancement"},
    {"Enter/Esc\tClose shortcut hints", "Enter/Esc\t关闭快捷键提示", "Entrée/Échap\tFermer les raccourcis"},
    {"0 in hints\tStop ALL auto hints for good", "提示按 0\t永久关闭全部自动提示", "0 dans l'aide\tArrêter toute aide auto"},
    {"Settings: 7\tRestore automatic hints", "设置第 7 项\t恢复自动提示", "Réglage 7\tRéactiver l'aide auto"},
    {"H\tStill works if auto hints off", "H\t自动提示关闭后仍可用", "H\tReste actif sans aide auto"}
};

static void information(int about) {
    ui_language_set(app_locale == 0 ? UI_CHINESE : app_locale == 2 ? UI_FRENCH : UI_ENGLISH);
    ui_information("nTexts", L("文本阅读器", "Text reader", "Lecteur de textes"),
                   help_lines, sizeof(help_lines) / sizeof(*help_lines),
                   "GPL-3.0-or-later", about != 0);
}

void about_page(Gc gc, AppState *app) {
    (void)gc; (void)app;
    information(1);
}

void usage_page(Gc gc, AppState *app) {
    (void)gc; (void)app;
    information(0);
}

static uint32_t shortcut_hints_seen;

int shortcut_hints(Gc gc, AppState *app, const char *data_dir,
                          uint32_t context, int search_active, int manual) {
    const UiTheme *t = &ui_themes[app->theme];
    const char *title;
    const char *lines[13];
    unsigned count, top = 0;
    if (!manual && (app->shortcut_hints_disabled || (shortcut_hints_seen & context))) return 0;
    shortcut_hints_seen |= context;
    if (context == SHORTCUT_HOME) {
        title = L("主页快捷键", "Home shortcuts", "Raccourcis : accueil");
        lines[0] = L("上/下\t选择书籍或菜单", "Up/Down\tSelect book or action", "Haut/Bas\tChoisir livre ou action");
        lines[1] = L("Enter\t打开所选，继续阅读", "Enter\tOpen / resume reading", "Entrée\tOuvrir / reprendre");
        lines[2] = L("0\t浏览 Documents", "0\tBrowse Documents", "0\tParcourir Documents");
        lines[3] = L("(-)\t打开阅读设置", "(-)\tOpen settings", "(-)\tOuvrir les réglages");
        lines[4] = L("H\t打开快捷键提示", "H\tOpen shortcut hints", "H\tAfficher les raccourcis");
        lines[5] = L("Esc\t退出 nTexts", "Esc\tExit nTexts", "Échap\tQuitter nTexts");
        count = 6;
    } else if (context == SHORTCUT_BROWSER) {
        title = L("书库快捷键", "Library shortcuts", "Raccourcis : bibliothèque");
        lines[0] = L("上/下\t选择文件或目录", "Up/Down\tSelect file or folder", "Haut/Bas\tChoisir fichier ou dossier");
        lines[1] = L("Enter\t打开文件或进入目录", "Enter\tOpen file or folder", "Entrée\tOuvrir fichier ou dossier");
        lines[2] = L("F\t按部分文件名筛选", "F\tFilter by part of name", "F\tFiltrer une partie du nom");
        lines[3] = L("0\t清除文件名筛选", "0\tClear filename filter", "0\tEffacer le filtre des noms");
        lines[4] = L("Esc\t上级目录或主页", "Esc\tParent folder / home", "Échap\tDossier parent / accueil");
        lines[5] = L("H\t打开快捷键提示", "H\tOpen shortcut hints", "H\tAfficher les raccourcis");
        count = 6;
    } else if (search_active) {
        title = L("阅读搜索快捷键", "Search shortcuts", "Raccourcis : recherche");
        lines[0] = L("Enter/下/F\t查找下一处", "Enter/Down/F\tNext match", "Entrée/Bas/F\tRésultat suivant");
        lines[1] = L("上\t查找上一处", "Up\tPrevious match", "Haut\tRésultat précédent");
        lines[2] = L("左/右\t翻页查看跨页匹配词", "Left/Right\tPages / long matches", "Gauche/Droite\tPages du résultat");
        lines[3] = L("Esc\t结束搜索，留在阅读页", "Esc\tEnd search; keep reading", "Échap\tFinir la recherche ici");
        lines[4] = L("Menu\t更多功能", "Menu\tMore actions", "Menu\tPlus d'actions");
        lines[5] = L("G\t跳转", "G\tGo to", "G\tAller à");
        lines[6] = L("B\t添加书签", "B\tAdd bookmark", "B\tAjouter un signet");
        lines[7] = L("H\t打开快捷键提示", "H\tOpen shortcut hints", "H\tAfficher les raccourcis");
        count = 8;
    } else {
        title = L("阅读快捷键", "Reader shortcuts", "Raccourcis : lecture");
        lines[0] = L("左/右\t翻页", "Left/Right\tTurn pages", "Gauche/Droite\tChanger de page");
        lines[1] = L("上/下\t按物理行移动", "Up/Down\tMove by source lines", "Haut/Bas\tSe déplacer par ligne");
        lines[2] = L("Ctrl+上/下\t跳到开头/结尾", "Ctrl+Up/Down\tStart/end of text", "Ctrl+Haut/Bas\tDébut/fin du texte");
        lines[3] = L("Ctrl+左/右\t上一章/下一章", "Ctrl+Left/Right\tPrevious/next chapter", "Ctrl+Gauche/Droite\tChapitre préc./suivant");
        lines[4] = L("F\t搜索", "F\tSearch", "F\tRechercher");
        lines[5] = L("B\t添加当前位置书签", "B\tBookmark this position", "B\tAjouter un signet ici");
        lines[6] = L("G\t跳转", "G\tGo to", "G\tAller à");
        lines[7] = L("Menu\t功能与设置", "Menu\tActions and settings", "Menu\tActions et réglages");
        lines[8] = L("Esc\t保存进度并关闭书籍", "Esc\tSave and close book", "Échap\tEnregistrer et fermer");
        count = 9;
    }
    app_log("hints", "show context=%lu manual=%d search=%d",
            (unsigned long)context, manual, search_active);
    lines[count++] = TXT_HINTS_CLOSE_ONCE;
    lines[count++] = TXT_HINTS_DISABLE;
    lines[count++] = TXT_HINTS_REOPEN;
    lines[count++] = TXT_HINTS_RESTORE;
    unsigned limit = count > UI_VISIBLE_ROWS ? count - UI_VISIBLE_ROWS : 0;
    for (;;) {
        int key;
        gui_gc_begin(gc);
        ui_draw_header(gc, t, title);
        for (unsigned i = top; i < count && i < top + UI_VISIBLE_ROWS; ++i)
            ui_draw_table_row(gc, t, UI_LIST_Y + (int)(i - top) * UI_TABLE_ROW_HEIGHT, lines[i]);
        ui_draw_footer(gc, t, L("上下滚动 Enter/Esc关闭 0关闭自动提示",
                       "Up/Down scroll Enter/Esc close 0 auto off",
                       "Haut/Bas défiler Enter/Esc fermer 0 sans auto"));
        ui_gc_finish(gc);
        gui_gc_blit_to_screen(gc);
        key = wait_key(REPEAT_HORIZONTAL);
        if (key == 5 || key == 6) return 1;
        if ((key == 1 || key == 3) && top) --top;
        if ((key == 2 || key == 4) && top < limit) ++top;
        if (key == 12) {
            uint32_t old_disabled = app->shortcut_hints_disabled;
            app->shortcut_hints_disabled = 1;
            if (!storage_save_app(app, data_dir)) {
                app->shortcut_hints_disabled = old_disabled;
                debug_fail_errno("shortcut_hints:disable", data_dir);
            }
            return 1;
        }
    }
}

void shortcut_hints_reset(void) {
    shortcut_hints_seen = 0;
}
