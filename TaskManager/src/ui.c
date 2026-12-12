#include "tasks.h"
#include "common/repeat.h"
#include "common/ui.h"

#include <libndls.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VISIBLE_ROWS (UI_VISIBLE_ROWS / 2)
#define DETAIL_ROWS ((UI_VISIBLE_ROWS - 1) / 2u)
#define T(en, zh, fr) ui_text(en, zh, fr)

static UiCanvas canvas;
static const UiTheme *const theme = &ui_themes[0];

static const char *const help[][3] = {
    {"Objects\tTasks and memory pools", "对象\t任务和内存池", "Objets\tTâches et pools mémoire"},
    {"Objects\tEvent groups and queues", "对象\t事件组和队列", "Objets\tGroupes d'événements et files"},
    {"Up / Down\tSelect item", "上 / 下\t选择项目", "Haut / Bas\tChoisir un élément"},
    {"Left / Right\tSkip a page", "左 / 右\t翻页", "Gauche / Droite\tChanger de page"},
    {"Enter\tOpen details", "Enter\t查看详情", "Entrée\tOuvrir les détails"},
    {"1 / R\tRefresh list", "1 / R\t刷新列表", "1 / R\tActualiser la liste"},
    {"Details: arrows\tPage through details", "详情：方向键\t翻页", "Détails : flèches\tChanger de page"},
    {"Details: R\tRefresh details", "详情：R\t刷新详情", "Détails : R\tActualiser les détails"},
    {"Details: 1\tTerminate task", "详情：1\t终止任务", "Détails : 1\tTerminer une tâche"},
    {"Details: 1\tDelete object", "详情：1\t删除对象", "Détails : 1\tSupprimer un objet"},
    {"Terminate / delete\tMay freeze OS", "终止 / 删除\t可能导致系统死机", "Terminer / supprimer\tRisque de blocage système"},
    {"Terminate / delete\tMay lose data", "终止 / 删除\t可能导致数据丢失", "Terminer / supprimer\tRisque de perte de données"},
    {"Interrupt pause\tPhysical Enter/Esc", "暂停中断\t使用实体 Enter/Esc", "Pause interruptions\tEntrée/Échap physiques"},
    {"Physical Enter/Esc\tRestore exact prior state", "实体 Enter/Esc\t恢复先前中断状态", "Entrée/Échap physiques\tRétablir l'état exact d'avant"},
    {"Original TaskManager\tcompu / Excale", "原版 TaskManager\tcompu / Excale", "TaskManager original\tcompu / Excale"}
};

static const char *title(unsigned kind) {
    switch (kind) {
    case OBJECT_TASK: return T("Tasks", "任务", "Tâches");
    case OBJECT_POOL: return T("Memory pools", "内存池", "Pools mémoire");
    case OBJECT_EVENT: return T("Event groups", "事件组", "Groupes d'événements");
    case OBJECT_QUEUE: return T("Queues", "队列", "Files");
    case 4: return T("Settings", "设置", "Réglages");
    default: return T("About", "关于", "À propos");
    }
}

static const char *status(unsigned state) {
    switch (state) {
    case 0: return T("Ready", "就绪", "Prête");
    case 1: return T("Suspended", "挂起", "Suspendue");
    case 2: return T("Sleeping", "休眠", "En sommeil");
    case 3: return T("Mailbox wait", "等待邮箱", "Attend boîte");
    case 4: return T("Queue wait", "等待队列", "Attend file");
    case 5: return T("Pipe wait", "等待管道", "Attend tube");
    case 6: return T("Semaphore wait", "等待信号量", "Attend sémaphore");
    case 7: return T("Event wait", "等待事件", "Attend événement");
    case 8: return T("Partition wait", "等待分区", "Attend partition");
    case 9: return T("Memory wait", "等待内存", "Attend mémoire");
    case 10: return T("Driver wait", "等待驱动", "Attend pilote");
    case 11: return T("Finished", "已完成", "Finie");
    case 12: return T("Terminated", "已终止", "Terminée");
    default: return T("Unknown", "未知", "Inconnue");
    }
}

static const char *error_text(const char *error) {
#define ERROR(en, zh, fr) if (!strcmp(error, en)) return T(en, zh, fr)
    ERROR("Success", "成功", "Succès");
    ERROR("Invalid event group", "事件组无效", "Groupe d'événements invalide");
    ERROR("Invalid memory pool", "内存池无效", "Pool mémoire invalide");
    ERROR("Invalid queue", "队列无效", "File invalide");
    ERROR("Invalid task", "任务无效", "Tâche invalide");
    ERROR("Invalid object count", "对象数量无效", "Nombre d'objets invalide");
    ERROR("Not enough memory", "内存不足", "Mémoire insuffisante");
    ERROR("List changed; refresh again", "列表已变，请刷新", "Liste modifiée : actualisez");
    ERROR("Object disappeared or was replaced", "对象已消失或被替换", "Objet disparu ou remplacé");
    ERROR("Protected object; action refused", "对象受保护，操作被拒绝", "Objet protégé : action refusée");
    ERROR("Nucleus error", "Nucleus 错误", "Erreur Nucleus");
    ERROR("Current application task is protected", "当前应用任务受保护", "Tâche de l'application protégée");
    ERROR("Task has already stopped", "任务已停止", "Tâche déjà arrêtée");
    ERROR("Unknown task state; action refused", "状态未知，操作被拒绝", "État inconnu : action refusée");
    ERROR("Unsupported Ndless native dispatcher", "不支持此 Ndless 原生分派器", "Répartiteur Ndless incompatible");
    ERROR("Unsupported Nucleus task routines", "不支持此 Nucleus 任务接口", "Routines de tâches incompatibles");
    ERROR("Unsupported Nucleus pool/event/queue routines", "不支持此 Nucleus 对象接口", "Routines d'objets incompatibles");
#undef ERROR
    return ui_error(error);
}

static void text(int y, const char *format, ...) {
    char line[192];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    ui_draw_row_text(canvas.gc, line, 10, y, UI_WIDTH - 20, Regular10, theme->fg);
}

static void clear(const char *heading) {
    ui_canvas_begin(&canvas);
    char line[96];
    snprintf(line, sizeof(line), "TaskManager - %s", heading);
    ui_draw_header(canvas.gc, theme, line);
}

static void present(void) {
    ui_canvas_end(&canvas);
    lcd_blit(ui_canvas_pixels(&canvas), SCR_320x240_565);
}

enum { BACK = 1, ACCEPT, UP, DOWN, LEFT, RIGHT, ACTION, REFRESH };

static int key(KeyRepeat *repeat) {
    for (unsigned elapsed = 0; ; elapsed = 20) {
        int k = 0;
        if (isKeyPressed(KEY_NSPIRE_ESC)) k = BACK;
        else if (isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_RET) ||
                 isKeyPressed(KEY_NSPIRE_CLICK)) k = ACCEPT;
        else if (isKeyPressed(KEY_NSPIRE_UP)) k = UP;
        else if (isKeyPressed(KEY_NSPIRE_DOWN)) k = DOWN;
        else if (isKeyPressed(KEY_NSPIRE_1)) k = ACTION;
        else if (isKeyPressed(KEY_NSPIRE_R)) k = REFRESH;
        else if (isKeyPressed(KEY_NSPIRE_LEFT)) k = LEFT;
        else if (isKeyPressed(KEY_NSPIRE_RIGHT)) k = RIGHT;
        bool move = k >= UP && k <= RIGHT;
        if (key_repeat(repeat, k, move, elapsed)) {
            if (!move) {
                wait_no_key_pressed();
                *repeat = (KeyRepeat){0};
            }
            return k;
        }
        msleep(20);
    }
}

static void message(const char *heading, const char *body, int result) {
    char text[512];
    if (!strcmp(body, "CX 4.5.5.79 / CX II 6.4.0.74 and Ndless r2023 required"))
        snprintf(text, sizeof(text), "%s\nCX: 4.5.5.79 / CX II: 6.4.0.74\nNdless r2023",
            T("Required:", "需要：", "Requis :"));
    else snprintf(text, sizeof(text), "%s", error_text(body));
    if (result) {
        size_t used = strlen(text);
        snprintf(text + used, sizeof(text) - used, "\n%s: %d", T("Code", "代码", "Code"), result);
    }
    ui_message(heading, text);
}

static bool confirm(const Object *object) {
    char text[320];
    snprintf(text, sizeof(text), "%.8s @ %08lX\n%s\n%s", object->name, (unsigned long)object->address,
        T("May freeze the OS or lose data.", "可能导致死机或数据丢失。", "Risque : blocage, perte de données."),
        T("Only act on objects you know.", "仅操作用途明确的对象。", "Objet connu uniquement."));
    bool accepted = ui_confirm(object->kind == OBJECT_TASK ?
        T("Terminate task?", "终止任务？", "Terminer la tâche ?") :
        T("Delete object?", "删除对象？", "Supprimer l'objet ?"), text,
        object->kind == OBJECT_TASK ? T("Terminate", "终止", "Terminer") : T("Delete", "删除", "Supprimer"),
        T("Cancel", "取消", "Annuler")) == 1;
    wait_no_key_pressed();
    return accepted;
}

static void field(unsigned *index, unsigned page, const char *label, const char *format, ...) {
    unsigned row = (*index)++;
    if (row / DETAIL_ROWS != page) return;
    int y = UI_LIST_Y + UI_ROW_HEIGHT + (int)(row % DETAIL_ROWS) * UI_ROW_HEIGHT * 2;
    ui_draw_row_text(canvas.gc, label, 10, y, UI_WIDTH - 20, Regular9, theme->muted);
    char value[96];
    va_list args;
    va_start(args, format);
    vsnprintf(value, sizeof(value), format, args);
    va_end(args);
    ui_draw_row_text(canvas.gc, value, 12, y + UI_ROW_HEIGHT, UI_WIDTH - 24, Regular10, theme->fg);
}

static unsigned detail_fields(const Object *object, unsigned page) {
    unsigned n = 0;
#define FIELD(label, ...) field(&n, page, label, __VA_ARGS__)
    FIELD(T("Name", "名称", "Nom"), "%.8s", object->name);
    FIELD(T("Address", "地址", "Adresse"), "%08lX", (unsigned long)object->address);
    switch (object->kind) {
    case OBJECT_TASK:
        FIELD(T("State", "状态", "État"), "%u (%s)", object->data.task.status, status(object->data.task.status));
        FIELD(T("RTOS state", "RTOS 状态", "État RTOS"), "%s", task_status(object->data.task.status));
        FIELD(T("Scheduled", "调度次数", "Ordonnancements"), "%u", object->data.task.scheduled);
        FIELD(T("Priority", "优先级", "Priorité"), "%u", object->data.task.priority);
        FIELD(T("Preemption", "抢占", "Préemption"), "%u (%s)", object->data.task.preempt,
            object->data.task.preempt == 10 ? T("Yes", "是", "Oui") : T("No", "否", "Non"));
        FIELD(T("Time slice", "时间片", "Quantum"), "%u", object->data.task.time_slice);
        FIELD(T("Stack base", "栈基址", "Base de pile"), "%08lX", (unsigned long)object->data.task.stack_base);
        FIELD(T("Stack size", "栈大小", "Taille de pile"), "%u", object->data.task.stack_size);
        FIELD(T("Minimum stack", "最小栈空间", "Pile minimale"), "%u", object->data.task.minimum_stack);
        FIELD(T("Entry", "入口", "Entrée"), "%08lX", (unsigned long)object->data.task.entry);
        FIELD(T("Current task", "当前任务", "Tâche courante"), "%s", object->address == native_current() ? T("Yes", "是", "Oui") : T("No", "否", "Non"));
        break;
    case OBJECT_POOL:
        FIELD(T("Start", "起始地址", "Début"), "%08lX", (unsigned long)object->data.pool.start);
        FIELD(T("Pool size", "内存池大小", "Taille du pool"), "%u", object->data.pool.size);
        FIELD(T("Min. allocation", "最小分配量", "Allocation minimale"), "%u", object->data.pool.minimum);
        FIELD(T("Available", "可用空间", "Disponible"), "%u", object->data.pool.available);
        FIELD(T("Suspend type", "挂起类型", "Type de suspension"), "%u", object->data.pool.suspend);
        FIELD(T("Tasks waiting", "等待任务数", "Tâches en attente"), "%u", object->data.pool.waiting);
        FIELD(T("First task", "首个任务", "Première tâche"), "%08lX", (unsigned long)object->data.pool.first_task);
        break;
    case OBJECT_EVENT:
        FIELD(T("Event flags", "事件标志", "Indicateurs"), "%08X (%u)", object->data.event.flags, object->data.event.flags);
        FIELD(T("Tasks waiting", "等待任务数", "Tâches en attente"), "%u", object->data.event.waiting);
        FIELD(T("First task", "首个任务", "Première tâche"), "%08lX", (unsigned long)object->data.event.first_task);
        break;
    case OBJECT_QUEUE:
        FIELD(T("Start", "起始地址", "Début"), "%08lX", (unsigned long)object->data.queue.start);
        FIELD(T("Queue size", "队列大小", "Taille de file"), "%u", object->data.queue.size);
        FIELD(T("Available", "可用空间", "Disponible"), "%u", object->data.queue.available);
        FIELD(T("Messages", "消息数", "Messages"), "%u", object->data.queue.messages);
        FIELD(T("Message type", "消息类型", "Type de message"), "%u", object->data.queue.message_type);
        FIELD(T("Message size", "消息长度", "Taille de message"), "%u", object->data.queue.message_size);
        FIELD(T("Suspend type", "挂起类型", "Type de suspension"), "%u", object->data.queue.suspend);
        FIELD(T("Tasks waiting", "等待任务数", "Tâches en attente"), "%u", object->data.queue.waiting);
        FIELD(T("First task", "首个任务", "Première tâche"), "%08lX", (unsigned long)object->data.queue.first_task);
        break;
    }
#undef FIELD
    return (n + DETAIL_ROWS - 1) / DETAIL_ROWS;
}

static void details(Object selected) {
    unsigned page = 0;
    KeyRepeat repeat = {0};
    for (;;) {
        Object live;
        int result = native_info(selected.kind, selected.address, &live);
        if (result || !object_same(&live, &selected)) {
            message(T("Object unavailable", "对象不可用", "Objet indisponible"), native_error(result ? result : -1003), result);
            return;
        }
        clear(title(selected.kind));
        unsigned pages = detail_fields(&live, page);
        text(UI_LIST_Y, "%s %u/%u", T("Page", "页", "Page"), page + 1, pages);
        char hint[96];
        snprintf(hint, sizeof(hint), "←→%s R:%s 1:%s Esc:%s",
            T("page", "翻页", "page"), T("refresh", "刷新", "actu."),
            selected.kind == OBJECT_TASK ? T("terminate", "终止", "terminer") : T("delete", "删除", "supprimer"),
            T("back", "返回", "retour"));
        ui_draw_footer(canvas.gc, theme, hint);
        present();
        int k = key(&repeat);
        if (k == BACK) return;
        if ((k == LEFT || k == UP) && page) --page;
        if ((k == RIGHT || k == DOWN) && page + 1 < pages) ++page;
        if (k != ACTION) continue;
        const char *blocked = object_blocked(&live, native_current(), native_current());
        if (blocked) {
            message(T("Action refused", "操作被拒绝", "Action refusée"), blocked, 0);
            continue;
        }
        if (confirm(&selected)) {
            result = native_action(&selected);
            message(result ? T("Action failed", "操作失败", "Échec") : T("Action complete", "操作完成", "Action terminée"), native_error(result), result);
            return;
        }
    }
}

static void listing(ObjectKind kind) {
    Object *objects = NULL;
    unsigned count = 0, selection = 0;
    KeyRepeat repeat = {0};
    bool refresh = true;
    for (;;) {
        if (refresh) {
            Object selected;
            bool had_selection = count != 0;
            if (had_selection) selected = objects[selection];
            int result = native_list(kind, &objects, &count);
            if (result) {
                message(T("Refresh failed", "刷新失败", "Échec d'actualisation"), native_error(result), result);
                free(objects);
                return;
            }
            int found = had_selection ? object_find(objects, count, &selected) : -1;
            if (found >= 0) selection = (unsigned)found;
            else if (selection >= count) selection = count ? count - 1 : 0;
            refresh = false;
        }
        clear(title(kind));
        text(UI_LIST_Y, "%s: %u   %u/%u  ↑↓ ←→", T("Objects", "对象", "Objets"), count, count ? selection + 1 : 0, count);
        unsigned first = selection / VISIBLE_ROWS * VISIBLE_ROWS;
        for (unsigned i = first; i < count && i < first + VISIBLE_ROWS; ++i) {
            const Object *object = objects + i;
            int y = UI_LIST_Y + UI_ROW_HEIGHT + (int)(i - first) * UI_ROW_HEIGHT * 2;
            char line[128];
            bool selected = i == selection;
            snprintf(line, sizeof(line), "%.8s @ %08lX%s", object->name,
                (unsigned long)object->address, kind == OBJECT_TASK && object->address == native_current() ? " *" : "");
            if (selected) ui_fill(canvas.gc, 4, y - 2, UI_WIDTH - 8, 2 * UI_ROW_HEIGHT - 1, theme->highlight_bg);
            ui_draw_row_text(canvas.gc, line, 10, y, UI_WIDTH - 20, Regular10,
                selected ? theme->highlight_fg : theme->fg);
            if (kind == OBJECT_TASK)
                snprintf(line, sizeof(line), "%s | %s %u", status(object->data.task.status), T("Priority", "优先级", "Priorité"), object->data.task.priority);
            else if (kind == OBJECT_POOL)
                snprintf(line, sizeof(line), "%s: %u/%u (%u%%)", T("Free", "可用", "Libre"), object->data.pool.available, object->data.pool.size,
                    object->data.pool.size ? (unsigned)((uint64_t)object->data.pool.available * 100 / object->data.pool.size) : 0);
            else if (kind == OBJECT_EVENT)
                snprintf(line, sizeof(line), "%s: %08X", T("Flags", "标志", "Indicateurs"), object->data.event.flags);
            else
                snprintf(line, sizeof(line), "%u/%u | %s: %u", object->data.queue.available, object->data.queue.size, T("Msgs", "消息", "Msgs"), object->data.queue.messages);
            ui_draw_row_text(canvas.gc, line, 10, y + UI_ROW_HEIGHT, UI_WIDTH - 20, Regular9,
                selected ? theme->highlight_fg : theme->muted);
        }
        if (!count) text(70, "%s", T("No objects", "无对象", "Aucun objet"));
        ui_draw_footer(canvas.gc, theme,
            T("1/R: refresh  Enter: info  Esc: back", "1/R：刷新  Enter：详情  Esc：返回", "1/R: actu.  Enter: infos  Esc: retour"));
        present();
        int k = key(&repeat);
        if (k == BACK) break;
        if (k == UP && selection) --selection;
        if (k == DOWN && selection + 1 < count) ++selection;
        if (k == LEFT) selection = selection >= VISIBLE_ROWS ? selection - VISIBLE_ROWS : 0;
        if (k == RIGHT && count) selection = selection + VISIBLE_ROWS < count ? selection + VISIBLE_ROWS : count - 1;
        if (k == ACTION || k == REFRESH) refresh = true;
        if (k == ACCEPT && count) {
            details(objects[selection]);
            refresh = true;
        }
    }
    free(objects);
}

static void settings(void) {
    for (;;) {
        int off = 0;
        UiField fields[] = {
            {.label = T("Temporary interrupt pause", "临时关闭中断", "Pause temporaire des interruptions"), .type = UI_FIELD_LABEL},
            {.label = T("Timers and USB will pause.", "定时器和 USB 将暂停。", "Minuteries et USB en pause."), .type = UI_FIELD_LABEL},
            {.label = T("Enter/Esc restores the prior state.", "实体 Enter/Esc 恢复原状态。", "Enter/Esc : rétablir l'état initial."), .type = UI_FIELD_LABEL},
            {.label = T("Turn interrupts off", "关闭中断", "Couper les interruptions"), .type = UI_FIELD_CHECK, .value = &off}
        };
        if (!ui_form(title(4), fields, sizeof(fields) / sizeof(*fields)) || !off) return;
        wait_no_key_pressed();
        clear(title(4));
        text(56, "%s", T("Interrupts: off", "中断：关闭", "Interruptions : coupées"));
        text(106, "%s", T("Enter: restore", "实体 Enter：恢复", "Enter : rétablir"));
        text(140, "%s", T("Esc: restore and back", "Esc：恢复并返回", "Esc : rétablir et revenir"));
        ui_draw_footer(canvas.gc, theme, T("Physical keys only", "仅接受实体按键", "Touches physiques uniquement"));
        present();
        int previous = native_interrupts(-1);
        /* Only physical keys are safe until the exact IRQ/FIQ mask is back. */
        while (!isKeyPressed(KEY_NSPIRE_ENTER) && !isKeyPressed(KEY_NSPIRE_RET) &&
               !isKeyPressed(KEY_NSPIRE_ESC)) {}
        bool back = isKeyPressed(KEY_NSPIRE_ESC);
        native_interrupts(previous);
        wait_no_key_pressed();
        if (back) return;
    }
}

int task_ui(void) {
    ui_language_init();
    if (nl_ndless_rev() < 2023) {
        ui_message("TaskManager", T("Ndless r2023 required", "需要 Ndless r2023", "Ndless r2023 requis"));
        return 1;
    }
    const char *error;
    if (!native_open(&error)) {
        message(T("Cannot open", "无法打开", "Ouverture impossible"), error, 0);
        return 1;
    }
    if (!ui_canvas_open(&canvas)) {
        message(T("Cannot open", "无法打开", "Ouverture impossible"), "Not enough memory", 0);
        return 1;
    }
    int selected = 0;
    const char *categories[] = {
        title(0), title(1), title(2), title(3), title(4),
        T("Help", "帮助", "Aide"), title(5), T("Exit", "退出", "Quitter")
    };
    for (;;) {
        selected = ui_menu(&canvas, "TaskManager", categories, 8, selected);
        if (selected < 0 || selected == 7) break;
        if (selected < 4) listing((ObjectKind)selected);
        else if (selected == 4) settings();
        else ui_information("TaskManager",
            T("Inspect Nucleus tasks and kernel objects.", "查看 Nucleus 任务和内核对象。", "Inspection des tâches et objets Nucleus."),
            help, sizeof(help) / sizeof(*help), "GPL-3.0-or-later", selected == 6);
    }
    ui_canvas_close(&canvas);
    return 0;
}
