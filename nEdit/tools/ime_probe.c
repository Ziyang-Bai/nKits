#include <ndialog.h>
#include <syscall-list.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define RAM_START 0x10000000u
#define RAM_END 0x14000000u
#define EVENT_LIMIT 512u

extern uint32_t ime_probe_trampoline[5];
extern void ime_probe_event_entry(void);
extern int ime_probe_exchange(volatile uint32_t *entry, const uint32_t *expected,
                              const uint32_t *replacement);

typedef struct {
    unsigned seq;
    struct s_ns_event original;
    unsigned short ascii;
    bool enabled;
} Event;

typedef struct Snapshot {
    struct Snapshot *next;
    const char *reason;
    unsigned seq;
    int length;
    size_t units;
    bool present;
    char status[96];
    uint16_t text[];
} Snapshot;

static struct {
    ndialog_t *dlg;
    volatile bool active, enabled;
    bool installed;
    volatile uint32_t *entry;
    uint32_t original[2], patch[2], final[2];
    const char *hook_status;
    int (*get_event)(struct s_ns_event *);
    struct {
        unsigned key;
        bool down;
    } held[2];
    Event events[EVENT_LIMIT];
    unsigned seq, event_count, dropped, mapped_down[2], mapped_up[2];
    unsigned last_mapped, snapshot_errors;
    Snapshot *first, *last;
    char result_path[FILENAME_MAX], log_path[FILENAME_MAX];
    char set_status[96], save_status[96], reload_status[96];
} probe;

static bool ram_range(uintptr_t addr, size_t size) {
    return addr >= RAM_START && addr < RAM_END && size <= RAM_END - addr;
}

/* Same checked Ndless dispatcher layout used by common/resident.c. */
static const uint32_t *native_table(void) {
    uintptr_t addr = *(volatile uint32_t *)0x10000028u;
    if ((addr & 3) || addr < RAM_START + 8 || !ram_range(addr - 8, 0xf0))
        return NULL;
    const uint32_t *p = (const uint32_t *)addr;
    if (p[-2] != 0x4e455854u || p[0] != 0xe92d000fu ||
        p[26] != 0x159f2070u || p[27] != 0xe7920100u)
        return NULL;
    uintptr_t table = p[56];
    if ((table & 3) || !ram_range(table, (__SYSCALLS_LAST + 1) * 4))
        return NULL;
    return (const uint32_t *)table;
}

static void install_hook(void) {
    const uint32_t *table = native_table();
    probe.hook_status = "Native table fingerprint refused; events unavailable";
    if (!table) return;
    volatile uint32_t *entry = (volatile uint32_t *)table[e_get_event];
    probe.hook_status = "get_event address refused; events unavailable";
    if (((uintptr_t)entry & 3) || !ram_range((uintptr_t)entry, 0x78)) return;
    probe.entry = entry;
    probe.original[0] = entry[0];
    probe.original[1] = entry[1];
    probe.hook_status = "get_event fingerprint refused; existing hook untouched";
    if (entry[0] != 0xe92d4070u || entry[1] != 0xe59f5068u) return;
    ime_probe_trampoline[0] = entry[0];
    ime_probe_trampoline[1] = 0xe59f5000u;
    ime_probe_trampoline[2] = 0xe59ff000u;
    ime_probe_trampoline[3] = entry[29];
    ime_probe_trampoline[4] = (uint32_t)(entry + 2);
    probe.get_event = (void *)ime_probe_trampoline;
    probe.patch[0] = 0xe51ff004u;
    probe.patch[1] = (uint32_t)ime_probe_event_entry;
    if (!ime_probe_exchange(entry, probe.original, probe.patch)) {
        probe.hook_status = "get_event changed; install refused";
        return;
    }
    probe.installed = true;
    probe.hook_status = "Installed; rewrite starts OFF";
}

/* No SDK/SWI calls here: only the original native get_event and memory writes. */
int ime_probe_event_read(struct s_ns_event *event) {
    int result = probe.get_event(event);
    if (result != 1 || !probe.active) return result;
    unsigned seq = ++probe.seq;
    Event *log = NULL;
    if (probe.event_count < EVENT_LIMIT) {
        log = &probe.events[probe.event_count++];
        log->seq = seq;
        log->original = *event;
        log->enabled = probe.enabled;
    } else ++probe.dropped;
    int index = -1;
    if (event->type == 8 && probe.enabled) {
        if (event->ascii == 'i') index = 0;
        else if (event->ascii == 'o') index = 1;
        if (index >= 0) {
            probe.held[index].key = event->key;
            probe.held[index].down = true;
            ++probe.mapped_down[index];
        }
    } else if (event->type == 16) {
        /* Key-up can have ascii=0. Pair it using the original physical key. */
        for (int i = 0; i < 2; ++i) {
            if (probe.held[i].down && probe.held[i].key == event->key) {
                index = i;
                probe.held[i].down = false;
                break;
            }
        }
        if (index < 0 && probe.enabled) {
            if (event->ascii == 'i') index = 0;
            else if (event->ascii == 'o') index = 1;
        }
        if (index >= 0) ++probe.mapped_up[index];
    }
    if (index >= 0) {
        event->ascii = index ? 0x597d : 0x4f60;
        probe.last_mapped = seq;
    }
    if (log) log->ascii = event->ascii;
    return result;
}

static bool restore_hook(void) {
    probe.active = false;
    probe.enabled = false;
    if (!probe.installed) {
        if (probe.entry) {
            probe.final[0] = probe.entry[0];
            probe.final[1] = probe.entry[1];
        }
        return true;
    }
    bool ok = ime_probe_exchange(probe.entry, probe.patch, probe.original) != 0;
    probe.final[0] = probe.entry[0];
    probe.final[1] = probe.entry[1];
    probe.hook_status = ok ? "Restored original get_event" :
                            "RESTORE REFUSED: code retained; RESTART REQUIRED";
    return ok;
}

static Snapshot *snapshot(const char *reason) {
    void *widget = ndlg_get_last_widget(probe.dlg);
    int length = -1;
    uint16_t *text = widget ? _TextEntry_getTextExpression(widget, &length) : NULL;
    size_t units = text ? utf16_strlen(text) : 0;
    if (units > (SIZE_MAX - sizeof(Snapshot)) / sizeof(uint16_t) - 1) {
        ++probe.snapshot_errors;
        return NULL;
    }
    Snapshot *s = malloc(sizeof(*s) + (units + 1) * sizeof(uint16_t));
    if (!s) {
        ++probe.snapshot_errors;
        return NULL;
    }
    s->next = NULL;
    s->reason = reason;
    s->seq = ++probe.seq;
    s->length = length;
    s->units = units;
    s->present = text != NULL;
    snprintf(s->status, sizeof(s->status), "%s", text ? "captured" : "getter NULL");
    if (text) memcpy(s->text, text, (units + 1) * sizeof(uint16_t));
    else s->text[0] = 0;
    if (probe.last) probe.last->next = s;
    else probe.first = s;
    probe.last = s;
    return s;
}

static void set_text(void *data __attribute__((unused))) {
    static const uint16_t text[] = {0x4f60, 0x597d, 0};
    snapshot("whole-set-before");
    void *widget = ndlg_get_last_widget(probe.dlg);
    if (!widget) {
        strcpy(probe.set_status, "TextEntry missing");
        return;
    }
    TextEntry_setTextExpression(widget, (const char *)text, 0);
    snapshot("whole-set-after");
    strcpy(probe.set_status, "Whole-text setter called (p3=0)");
}

static void save_text(void *data __attribute__((unused))) {
    Snapshot *s = snapshot("save-getter");
    if (!s || !s->present) {
        strcpy(probe.save_status, "Getter/copy failed; file untouched");
        return;
    }
    FILE *file = fopen(probe.result_path, "wb");
    if (!file) {
        snprintf(probe.save_status, sizeof(probe.save_status), "open: %s", strerror(errno));
    } else {
        /* CX II is little-endian; save the actual getter units, without its NUL. */
        bool ok = fwrite("\xff\xfe", 1, 2, file) == 2 &&
                  fwrite(s->text, sizeof(uint16_t), s->units, file) == s->units;
        if (fflush(file)) ok = false;
        if (fclose(file)) ok = false;
        if (ok)
            snprintf(probe.save_status, sizeof(probe.save_status),
                     "OK: BOM + %lu UTF16LE units", (unsigned long)s->units);
        else strcpy(probe.save_status, "write/close failed; file may be partial");
    }
    snprintf(s->status, sizeof(s->status), "%s", probe.save_status);
}

static void reload_text(void *data __attribute__((unused))) {
    FILE *file = fopen(probe.result_path, "rb");
    uint16_t *text = NULL;
    bool ok = false;
    if (!file) {
        snprintf(probe.reload_status, sizeof(probe.reload_status), "open: %s", strerror(errno));
    } else {
        strcpy(probe.reload_status, "read/size/BOM failed; TextEntry unchanged");
        if (!fseek(file, 0, SEEK_END)) {
            long size = ftell(file);
            if (size >= 2 && !(size & 1) && (unsigned long)size <= SIZE_MAX - 2 &&
                !fseek(file, 0, SEEK_SET)) {
                unsigned char bom[2];
                size_t bytes = (size_t)size - 2;
                text = malloc(bytes + sizeof(uint16_t));
                if (text && fread(bom, 1, 2, file) == 2 && bom[0] == 0xff &&
                    bom[1] == 0xfe && fread(text, 1, bytes, file) == bytes) {
                    text[bytes / sizeof(uint16_t)] = 0;
                    ok = utf16_strlen(text) == bytes / sizeof(uint16_t);
                    if (!ok) strcpy(probe.reload_status, "Embedded NUL refused; TextEntry unchanged");
                }
                if (!text) strcpy(probe.reload_status, "No memory; TextEntry unchanged");
            }
        }
        if (fclose(file)) {
            ok = false;
            strcpy(probe.reload_status, "close failed; TextEntry unchanged");
        }
    }
    if (ok) {
        void *widget = ndlg_get_last_widget(probe.dlg);
        if (widget) {
            snapshot("reload-before");
            TextEntry_setTextExpression(widget, (const char *)text, 0);
            strcpy(probe.reload_status, "Read OK; whole-text setter called (p3=0)");
        } else strcpy(probe.reload_status, "TextEntry missing");
    }
    free(text);
    Snapshot *s = snapshot("reload-after");
    if (s) snprintf(s->status, sizeof(s->status), "%s", probe.reload_status);
}

static void toggle_events(void *data __attribute__((unused))) {
    snapshot(probe.enabled ? "events-off" : "events-on");
    if (probe.installed) probe.enabled = !probe.enabled;
}

static void inspect_text(void *data __attribute__((unused))) {
    snapshot("inspect-getter");
}

static bool result_paths(const char *program) {
    const char *slash = program ? strrchr(program, '/') : NULL;
    if (!slash || slash - program >= FILENAME_MAX) return false;
    int n = snprintf(probe.result_path, sizeof(probe.result_path),
                     "%.*s/ime-probe-result.txt.tns", (int)(slash - program), program);
    int m = snprintf(probe.log_path, sizeof(probe.log_path),
                     "%.*s/ime-probe-log.txt.tns", (int)(slash - program), program);
    return n >= 0 && n < (int)sizeof(probe.result_path) &&
           m >= 0 && m < (int)sizeof(probe.log_path);
}

static void log_event(FILE *file, const Event *log, bool rewritten) {
    const struct s_ns_event *e = &log->original;
    fprintf(file, "#%u %s enabled=%u timestamp=%08x type=%04x ascii=%04x "
                  "key=%08x x=%08x y=%08x unknown=%08x modifiers=%04x click=%02x\n",
            log->seq, rewritten ? "new" : "raw", (unsigned)log->enabled,
            e->timestamp, (unsigned)e->type,
            (unsigned)(rewritten ? log->ascii : e->ascii), e->key,
            e->cursor_x, e->cursor_y, e->unknown, (unsigned)e->modifiers,
            (unsigned)e->click);
}

static bool write_log(ndialog_result_t result) {
    FILE *file = fopen(probe.log_path, "wb");
    if (!file) return false;
    fprintf(file, "Native TextEntry probe\n"
                  "CX II CAS / OS 6.4.0.74 / Ndless r2023\n"
                  "Experiments: whole-text set/reload (p3=0); event-ascii rewrite.\n"
                  "Focus TextEntry manually before testing i/o.\n"
                  "Getter snapshots are copied in live native button callbacks.\n"
                  "Sequence numbers correlate events and getter snapshots below.\n\n"
                  "dialog=%d\nhook=%s\nentry=%08lx\n"
                  "before=%08lx %08lx\nexpected-hook=%08lx %08lx\n"
                  "after=%08lx %08lx\n"
                  "i down/up=%u/%u; o down/up=%u/%u\n"
                  "events recorded=%u dropped=%u; snapshot allocation errors=%u\n"
                  "Set: %s\nSave: %s\nReload: %s\nresult=%s\n\n",
            result, probe.hook_status, (unsigned long)probe.entry,
            (unsigned long)probe.original[0], (unsigned long)probe.original[1],
            (unsigned long)probe.patch[0], (unsigned long)probe.patch[1],
            (unsigned long)probe.final[0], (unsigned long)probe.final[1],
            probe.mapped_down[0], probe.mapped_up[0], probe.mapped_down[1], probe.mapped_up[1],
            probe.event_count, probe.dropped, probe.snapshot_errors,
            probe.set_status, probe.save_status, probe.reload_status, probe.result_path);
    for (unsigned i = 0; i < probe.event_count; ++i) {
        log_event(file, probe.events + i, false);
        log_event(file, probe.events + i, true);
    }
    for (Snapshot *s = probe.first; s; s = s->next) {
        fprintf(file, "\n#%u getter %s present=%u length-argument=%d units=%lu status=%s\n",
                s->seq, s->reason, (unsigned)s->present, s->length,
                (unsigned long)s->units, s->status);
        for (size_t i = 0; i < s->units; ++i)
            fprintf(file, "%04x%c", (unsigned)s->text[i], (i + 1) % 16 ? ' ' : '\n');
        fputc('\n', file);
    }
    bool ok = !ferror(file);
    if (fflush(file)) ok = false;
    if (fclose(file)) ok = false;
    return ok;
}

int main(int argc, char **argv) {
    if (nl_isstartup()) return 0;
    if (hwtype() != 1 || !is_cx2 || nl_ndless_rev() != 2023 ||
        *(volatile uint32_t *)0x10000020u != 0x1042aee0u) {
        show_msgbox("IME probe", "CX II CAS / OS 6.4.0.74 / Ndless r2023 required. No hook installed.");
        return 1;
    }
    if (!result_paths(argc > 0 ? argv[0] : NULL)) {
        show_msgbox("IME probe", "Program directory unavailable or path too long. No hook installed.");
        return 1;
    }
    strcpy(probe.set_status, "not used");
    strcpy(probe.save_status, "not used");
    strcpy(probe.reload_status, "not used");
    probe.dlg = ndlg_create("Native TextEntry probe");
    if (!probe.dlg) return 1;
    ndlg_set_button_bar(probe.dlg, NDLG_BTN_CLOSE);
    ndlg_set_padding(probe.dlg, 1, 2);
    char initial[256] = "abCD";
    /* ndialog labels are ASCII. Only the native TextEntry displays Chinese. */
    bool ok = ndlg_add_label(probe.dlg, "i/o starts OFF. Toggle, then focus Text.") >= 0 &&
              ndlg_begin_group(probe.dlg, DLG_LAYOUT_FLOW_H) >= 0 &&
              ndlg_add_button(probe.dlg, "Set U+4F60 U+597D", set_text, NULL) >= 0 &&
              ndlg_add_button(probe.dlg, "Save UTF16", save_text, NULL) >= 0 &&
              ndlg_end_group(probe.dlg) >= 0 &&
              ndlg_begin_group(probe.dlg, DLG_LAYOUT_FLOW_H) >= 0 &&
              ndlg_add_button(probe.dlg, "Reload", reload_text, NULL) >= 0 &&
              ndlg_add_button(probe.dlg, "Toggle i/o", toggle_events, NULL) >= 0 &&
              ndlg_add_button(probe.dlg, "Inspect", inspect_text, NULL) >= 0 &&
              ndlg_end_group(probe.dlg) >= 0 &&
              ndlg_add_text_entry(probe.dlg, "Text", initial, sizeof(initial)) >= 0;
    if (!ok) {
        ndlg_destroy(probe.dlg);
        show_msgbox("IME probe", "Dialog allocation failed. No hook installed.");
        return 1;
    }
    install_hook();
    probe.active = true;
    ndialog_result_t result = ndlg_show(probe.dlg);
    bool restored = restore_hook();
    /* On conflict another hook may still reference this image. Never unload it. */
    if (!restored) nl_set_resident();
    ndlg_destroy(probe.dlg);
    probe.dlg = NULL;
    bool logged = write_log(result);
    char report[1000], getter[160] = "No live getter snapshot; use Inspect or Save before Close.";
    if (probe.last) {
        Snapshot *s = probe.last;
        int n = snprintf(getter, sizeof(getter), "Getter #%u: present=%u len=%d units=%lu\nUTF16:",
                         s->seq, (unsigned)s->present, s->length, (unsigned long)s->units);
        for (size_t i = 0; i < s->units && i < 12 && n > 0 && n < (int)sizeof(getter); ++i)
            n += snprintf(getter + n, sizeof(getter) - n, " %04x", (unsigned)s->text[i]);
    }
    snprintf(report, sizeof(report),
             "Dialog=%d\n%s\nSet: %s\nSave: %s\nReload: %s\n"
             "i down/up=%u/%u; o down/up=%u/%u\n%s\n%s\n"
             "Log: %s\nime-probe-log.txt.tns (program directory)\n"
             "Result: ime-probe-result.txt.tns\n"
             "Check text, caret, selection and undo against the getter log.",
             result, probe.hook_status, probe.set_status, probe.save_status,
             probe.reload_status, probe.mapped_down[0], probe.mapped_up[0],
             probe.mapped_down[1], probe.mapped_up[1], getter,
             probe.last_mapped && (!probe.last || probe.last->seq < probe.last_mapped) ?
                 "No getter after latest rewrite." : "Inspect log sequence and actual TextEntry behavior.",
             logged ? "saved" : "WRITE FAILED");
    show_msgbox("IME probe report", report);
    while (probe.first) {
        Snapshot *next = probe.first->next;
        free(probe.first);
        probe.first = next;
    }
    refresh_osscr();
    if (!restored) _exit(1);
    return result == NDLG_RESULT_ERROR || !logged ? 1 : 0;
}
