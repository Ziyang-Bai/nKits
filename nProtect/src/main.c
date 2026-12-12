#include "protect.h"
#include "resident.h"
#include "resident_build.h"
#include "version.h"
#include "ui.h"
#include "browser.h"
#include "config_path.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define PROTECT_ID 0x6e505254u

static const t_key *const keys[] = {
#define PROTECT_NATIVE(key, name) &KEY_NSPIRE_##key,
    PROTECT_KEYS(PROTECT_NATIVE)
#undef PROTECT_NATIVE
};

typedef struct {
    Protect protect;
    ResidentExplorer policy;
} App;

static App state;
static const char title[] = "nProtect";
static char config_file[FILENAME_MAX];

static const char *const help[][3] = {
    {"My Documents\tHold secret keys to open", "我的文档\t按住秘密组合键打开", "Mes classeurs\tTenir les touches secrètes"},
    {"Settings\tChoose 1-4 keys", "设置\t选择 1–4 个按键", "Réglages\tChoisir 1–4 touches"},
    {"Key separator\t+ between keys", "按键分隔符\t用 + 连接各按键", "Séparateur\t+ entre les touches"},
    {"Confirm change\tHold the new keys", "确认更改\t按住新的组合键", "Valider le changement\tTenir les nouvelles touches"},
    {"Recent files\tStill accessible", "最近文档\t仍可访问", "Fichiers récents\tToujours accessibles"},
    {"Exit\tProtection stays active", "退出界面\t保护仍然运行", "Quitter\tProtection toujours active"},
    {"Inspired by\tExcale's nProtect", "功能参考\tExcale 的 nProtect", "D'après\tnProtect d'Excale"}
};

static bool held(const ProtectCombo *combo) {
    for (unsigned i = 0; i < combo->count; ++i)
        if (!resident_key_down(keys[combo->keys[i]])) return false;
    return combo->count != 0;
}

static ResidentExplore policy(void *data) {
    App *app = data;
    return !app->protect.enabled || held(&app->protect.combo) ?
        RESIDENT_EXPLORE_DOCUMENTS : RESIDENT_EXPLORE_DENY;
}

static bool load_config(Protect *protect) {
    char data[PROTECT_CONFIG_SIZE];
    FILE *file = fopen(config_file, "rb");
    size_t size;
    bool ok;
    if (!file) return false;
    size = fread(data, 1, sizeof(data), file);
    ok = !ferror(file);
    if (fclose(file)) ok = false;
    return ok && protect_decode(protect, data, size);
}

static bool save_config(const Protect *protect) {
    char data[PROTECT_CONFIG_SIZE];
    size_t size = protect_encode(protect, data);
    FILE *file = fopen(config_file, "wb");
    bool ok;
    if (!file) return false;
    ok = fwrite(data, 1, size, file) == size;
    if (fclose(file)) ok = false;
    return ok;
}

static bool authorize(const Protect *protect) {
    if (!protect->enabled) return true;
    unsigned choice = ui_confirm(title, ui_text(
        "Hold your secret keys and choose Unlock.",
        "按住秘密组合键，选择“解锁”。",
        "Maintenez les touches secrètes et choisissez Déverrouiller."),
        ui_text("Unlock", "解锁", "Déverrouiller"), ui_text("Cancel", "取消", "Annuler"));
    bool ok = choice == 1 && held(&protect->combo);
    wait_no_key_pressed();
    if (choice == 1 && !ok) ui_message(title, ui_text(
        "Keys not held. No changes.", "未按住组合键，设置不变。", "Touches non maintenues. Aucun changement."));
    return ok;
}

static void publish(App *app, const Protect *next) {
    bool saved = save_config(next);
    unsigned mask = resident_lock();
    app->protect = *next;
    resident_unlock(mask);
    if (!saved) ui_message(title, ui_text(
        "Active this session only: cannot save nprotect.cfg. Next boot may use '='.",
        "无法保存 nprotect.cfg，仅本次生效；下次开机可能使用“=”。",
        "Actif pour cette session : nprotect.cfg non enregistré. Au redémarrage, '=' peut être utilisé."));
}

static void configure(App *app) {
    Protect next = app->protect;
    int enabled = next.enabled;
    char text[PROTECT_CONFIG_SIZE], combo[PROTECT_CONFIG_SIZE];
    protect_format(&next.combo, combo);
    strcpy(text, combo);
    UiField fields[] = {
        {.label = ui_text("Protection", "保护", "Protection"),
         .type = UI_FIELD_CHECK, .value = &enabled},
        {.label = ui_text("Keys (1-4, +)", "密钥（1-4，+）", "Touches (1-4, +)"),
         .type = UI_FIELD_TEXT, .text = text, .capacity = sizeof(text)},
        {.label = ui_text("Hold keys to open My Documents.", "按住密钥打开“我的文档”。",
            "Maintenir les touches pour ouvrir."), .type = UI_FIELD_LABEL},
        {.label = ui_text("Browser only; recent files stay visible.", "仅保护入口，最近文档仍可访问。",
            "Récents accessibles ; accès au navigateur."), .type = UI_FIELD_LABEL},
        {.label = "nKits / GPL-3.0+", .type = UI_FIELD_LABEL}
    };
    if (!ui_form("nProtect " NKITS_VERSION, fields, sizeof(fields) / sizeof(*fields))) return;
    next.enabled = enabled != 0;
    if (!protect_parse(&next.combo, text)) {
        char message[360];
        snprintf(message, sizeof(message), "%s\n%s", ui_text(
            "Use 1-4 distinct keys joined by +:",
            "用 + 连接 1–4 个不同按键：",
            "1–4 touches distinctes séparées par + :"),
            "= CTRL SHIFT A-Z 0-9 PLUS MINUS MULTIPLY DIVIDE LP RP PERIOD SPACE "
            "VAR TRIG PI EXP SQU EE CAT FRAC NEGATIVE DEL TAB");
        ui_message(title, message);
        return;
    }
    protect_format(&next.combo, text);
    if (strcmp(text, combo)) {
        char message[360];
        snprintf(message, sizeof(message), ui_text(
            "Hold %s and choose Confirm to test the keys.",
            "按住 %s 并选择“确认”，验证组合键。",
            "Maintenez %s et choisissez Confirmer pour tester."),
            text);
        if (ui_confirm(title, message, ui_text("Confirm", "确认", "Confirmer"),
            ui_text("Cancel", "取消", "Annuler")) != 1) return;
        bool ok = held(&next.combo);
        wait_no_key_pressed();
        if (!ok) {
            ui_message(title, ui_text("Keys not held. No changes.",
                "未按住组合键，设置不变。", "Touches non maintenues. Aucun changement."));
            return;
        }
    }
    if (next.enabled && !app->protect.enabled &&
        ui_confirm(title, ui_text(
            "Enable protection? Hold the secret keys whenever opening My Documents.",
            "启用保护？每次打开“我的文档”都须按住秘密组合。",
            "Activer la protection ? Maintenez les touches secrètes pour ouvrir Mes classeurs."),
            ui_text("Enable", "启用", "Activer"), ui_text("Cancel", "取消", "Annuler")) != 1) return;
    if (next.enabled != app->protect.enabled || strcmp(text, combo)) publish(app, &next);
}

static void menu(App *app, bool first_setup) {
    UiCanvas canvas;
    int selected = 0;
    const char *items[] = {
        ui_text("Protection settings", "保护设置", "Réglages de protection"),
        ui_text("Help", "帮助", "Aide"),
        ui_text("About", "关于", "À propos"),
        ui_text("Exit", "退出", "Quitter")
    };
    if (!ui_canvas_open(&canvas)) {
        show_msgbox(title, ui_text("Cannot open menu.", "无法打开菜单。", "Menu indisponible."));
        return;
    }
    for (;;) {
        selected = ui_menu(&canvas, title, items, 4, selected);
        if (selected < 0 || selected == 3) break;
        if (selected == 0) {
            if (first_setup || authorize(&app->protect)) {
                first_setup = false;
                configure(app);
            }
        } else {
            ui_information(title, ui_text(
                "My Documents access protection.",
                "“我的文档”入口保护。",
                "Protection d'accès à Mes classeurs."),
                help, sizeof(help) / sizeof(*help), "GPL-3.0-or-later", selected == 2);
        }
    }
    ui_canvas_close(&canvas);
}

int main(void) {
    bool fresh = false, loaded = false;
    bool startup = nl_isstartup();
    ui_language_init();
    const char *error = NULL;
    App *app = resident_find(PROTECT_ID, NKITS_BUILD_ID, sizeof(state), &error);
    if (error) {
        if (!startup) ui_message(title, ui_error(error));
        return 1;
    }
    char legacy[FILENAME_MAX];
    const char *documents = config_documents(get_documents_dir());
    if (!browser_join_path(legacy, sizeof(legacy), documents, "nprotect.cfg") ||
        !config_path(config_file, sizeof(config_file), documents, "nprotect.cfg", legacy)) {
        if (!startup) ui_message(title, ui_text("Cannot move protection settings to ndless/nkits.",
            "无法将保护设置移至 ndless/nkits。", "Impossible de déplacer les réglages vers ndless/nkits."));
        return 1;
    }
    if (!app) app = resident_install(PROTECT_ID, NKITS_BUILD_ID, &state, sizeof(state), NULL, NULL, &fresh, &error);
    if (!app) {
        if (!startup) ui_message(title, error ? ui_error(error) :
            ui_text("Cannot install nProtect.", "无法安装 nProtect。", "Impossible d'installer nProtect."));
        return 1;
    }
    if (fresh) {
        protect_defaults(&app->protect);
        loaded = load_config(&app->protect);
        app->policy = policy;
    }
    if (!resident_explorer(PROTECT_ID, app->policy, &error)) {
        if (!startup) ui_message(title, error ? ui_error(error) : ui_text(
            "Explorer unsupported. Protection is off.", "不支持此文件浏览器，保护未启用。",
            "Explorateur non pris en charge. Protection inactive."));
        if (fresh) _exit(1);
        return 1;
    }
    if (!startup) {
        menu(app, fresh && !loaded);
        wait_no_key_pressed();
    }
    if (fresh) _exit(0);
    return 0;
}
