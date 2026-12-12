#include "resident.h"
#include "resident_check.h"
#include "resident_internal.h"
#include "resident_build.h"
#include "native_fs.h"
#ifndef NUSB_DIAGNOSTIC
#include "common/resident.h"
#include "common/settings_menu.h"
#include "common/language.h"
#include "common/draw.h"
#endif

#include <libndls.h>
#include <string.h>

extern uint32_t resident_gate_words[5];
extern uint32_t resident_trampoline[4];
extern int resident_publish(volatile uint32_t *entry, uint32_t *gate,
                            uint32_t first, uint32_t second);

static ResidentApi api;
static ResidentApi *active;

static bool usb_available(void) {
    return nl_hassyscall(TCT_Local_Control_Interrupts) &&
           nl_hassyscall(usb_register_driver) &&
           nl_hassyscall(device_get_ivars) && nl_hassyscall(device_get_softc) &&
           nl_hassyscall(usbd_get_interface_descriptor) &&
           nl_hassyscall(usbd_interface2endpoint_descriptor) &&
           nl_hassyscall(usbd_open_pipe) && nl_hassyscall(usbd_close_pipe) &&
           nl_hassyscall(usbd_alloc_xfer) && nl_hassyscall(usbd_free_xfer) &&
           nl_hassyscall(usbd_setup_xfer) && nl_hassyscall(usbd_transfer) &&
           nl_hassyscall(usbd_get_xfer_status) && nl_hassyscall(usbd_abort_pipe) &&
           nl_hassyscall(usbd_clear_endpoint_stall) &&
           nl_hassyscall(usbd_do_request_flags);
}

static const char *last_error(MscResult result) {
    switch (result) {
        case MSC_NO_DEVICE: return "USB disconnected; reconnect drive";
        case MSC_UNSUPPORTED: return "USB device unsupported";
        case MSC_TIMEOUT: return "USB timeout";
        case MSC_PROTOCOL_ERROR: return "USB protocol error";
        case MSC_CANCELLED: return "USB cancelled";
        case MSC_BUSY: return "USB busy";
        case MSC_STALLED: return "USB endpoint stalled";
        case MSC_COMMAND_FAILED: return "USB command failed";
        case MSC_WRITE_PROTECTED: return "USB drive is write-protected";
        default: return "USB I/O error";
    }
}

#ifndef NUSB_DIAGNOSTIC
static struct {
    SettingsMenu menu;
    void (*home)(void);
    void (*browser)(int);
    void (*message)(int, const uint16_t *, const uint16_t *, const char **);
    const volatile uint32_t *context;
    uint32_t refreshed, selected;
    bool request;
} shell;

static bool browsing(void) {
    uint32_t context = *shell.context;
    if (!resident_ram_range(context, 0x6e8)) return false;
    const uint32_t *pcl = (const uint32_t *)context;
    if (pcl[0x66c / 4]) return false; /* TI_PCL_GetCurrentMenu */
    const uint32_t *views = (const uint32_t *)pcl[0x6e4 / 4];
    return resident_ram_range((uint32_t)views, 32) && views[4] && (views[7] & 0xff) == 4;
}

static void menu_action(void *button, unsigned command, unsigned event) {
    (void)button;
    (void)command;
    if (api.foreground || shell.request || (event != 0x14c0bu && event != 0x14c0du)) return;
    shell.selected = msc_backend_generation();
    shell.request = true;
}

static void eject_message(MscResult result) {
    const char *text;
    if (result == MSC_OK)
        text = ui_text("Safe to remove the USB drive.", "现在可以拔出 USB 设备。", "Vous pouvez retirer le lecteur USB.");
    else if (result == MSC_NO_DEVICE)
        text = ui_text("USB drive absent or changed.", "USB 设备未连接或已更换。", "Lecteur USB absent ou remplacé.");
    else if (result == MSC_BUSY)
        text = ui_text("USB busy. Close USB documents and retry.", "USB 正忙。请关闭 USB 文档后重试。", "USB occupé. Fermez les documents USB et réessayez.");
    else
        text = ui_text("Eject failed. Do not unplug the drive.", "弹出失败，请勿拔出 USB 设备。", "Échec de l’éjection. Ne retirez pas le lecteur.");
    const uint16_t title[] = {'n','U','S','B',0};
    uint16_t body[96];
    const char *description[] = {"DLG", NULL};
    ui_utf8_to_u16(text, body, 96);
    shell.message(0, title, body, description);
}

static bool tick(void *state) {
    (void)state;
    return shell.context && !api.foreground && (shell.request ||
        (shell.refreshed != msc_backend_generation() && !api.session_active && !native_fs_busy()));
}

static void event(void *state, struct s_ns_event *ev) {
    /* Only service idle notifications, never redirect a key to a new view. */
    if (ev->type || !tick(state)) return;
    unsigned mask = resident_lock();
    resident_unlock(mask & ~0xc0u);
    if (shell.request) {
        shell.request = false;
        eject_message(api.eject(shell.selected));
    } else {
        shell.refreshed = msc_backend_generation();
        api.poll(NULL);
        if (browsing()) {
            /* The SDK's refresh_osscr pair restores document-list focus. */
            shell.home();
            shell.browser(0x1b5a);
        }
    }
    resident_unlock(mask);
}

static const char *install_shell(void) {
    bool fresh;
    const char *error;
    if (resident_install(NUSB_RESIDENT_MAGIC, NUSB_BUILD_ID, &shell, sizeof(shell),
                         tick, event, &fresh, &error) != &shell)
        return error ? error : "USB event hook conflict";
    shell.home = resident_native(e_refresh_homescr);
    shell.browser = resident_native(e_refresh_docbrowser);
    shell.message = resident_native(e_show_dialog_box2_);
    /* Follow refresh_homescr's active-view getter. The explorer is view 4
       in the same table; never invoke its opener from another application. */
    const uint32_t *home = (const uint32_t *)shell.home;
    const uint32_t *browser = (const uint32_t *)shell.browser;
    if (!home || !browser || !shell.message || home[0] != 0xe92d4070u ||
        (home[1] >> 24) != 0xeb || home[4] != 0xe59f4044u || home[6] != 0xe59056e4u ||
        !resident_ram_range(home[23], 4) || browser[0] != 0xe92d41f0u ||
        browser[1] != 0xe59f4610u || browser[2] != 0xe59f2610u ||
        browser[0x630 / 4] != home[23]) return "USB browser refresh unsupported";
    const uint32_t *view = (const uint32_t *)((uintptr_t)(home + 3) +
                           ((int32_t)(home[1] << 8) >> 6));
    if (!resident_ram_range((uint32_t)view, 24) || view[0] != 0xe59f100cu ||
        view[1] != 0xe5910000u || view[2] != 0xe59036e4u || view[3] != 0xe1d301dcu ||
        view[4] != 0xe12fff1eu || view[5] != home[23]) return "USB browser refresh unsupported";
    shell.context = (const uint32_t *)home[23];
    ui_language_init();
    if (!settings_menu(&shell.menu, SETTINGS_EJECT, true, menu_action, &error))
        return error;
    return NULL;
}
#endif

static const char *reuse(uint32_t addr, uint32_t entry, bool cas) {
    if (!resident_ram_range(addr, 5 * sizeof(uint32_t))) return "USB hook conflict";
    const uint32_t *gate = (const uint32_t *)addr;
    if (gate[0] != 0xe59ff004u || gate[1] != NUSB_RESIDENT_MAGIC)
        return "USB hook conflict";
    if (gate[2] != NUSB_RESIDENT_ABI) return "Restart to update nUSB";
    if (!resident_ram_range(gate[3], 4 * sizeof(uint32_t)) ||
        !resident_ram_range(gate[4], sizeof(ResidentApi))) return "USB hook conflict";
    const uint32_t *trampoline = (const uint32_t *)gate[3];
    if (!resident_prologue(trampoline[0], trampoline[1], cas) ||
        trampoline[2] != 0xe51ff004u || trampoline[3] != entry + 8)
        return "USB hook conflict";
    ResidentApi *found = (ResidentApi *)gate[4];
    switch (resident_check_api(found, NUSB_BUILD_ID)) {
        case RESIDENT_CONFLICT: return "USB hook conflict";
        case RESIDENT_UPDATE: return "Restart to update nUSB";
        case RESIDENT_BUSY: return "USB busy";
        case RESIDENT_UNAVAILABLE:
            if (!found->session_active) found->poll(NULL);
            if (found->state != RESIDENT_READY) return last_error(found->last_error);
            break;
        case RESIDENT_COMPATIBLE: break;
    }
    if (!found->folder_ready()) return "Restart to restore USB folder";
    active = found;
    return NULL;
}

const char *resident_init(bool *publisher) {
    static const unsigned entries[50] = {
        [47] = 0x10476258u, [49] = 0x10477278u
    };
    *publisher = false;
    active = NULL;
    if (!is_cx2) return "CX II required";
    /* r2022 guarantees these extensions; nl_hassyscall queries OS calls only. */
    if (nl_ndless_rev() < 2022 || !usb_available()) return "USB API unavailable";
    uint32_t marker = *(volatile uint32_t *)0x10000020u;
    uint32_t addr = nl_osvalue(entries, 50);
    bool cas = marker == 0x1042aee0u;
    if ((!cas && marker != 0x10429ec0u) ||
        addr != (cas ? 0x10477278u : 0x10476258u)) return "OS 6.4 required";
    volatile uint32_t *entry = (volatile uint32_t *)addr;
    uint32_t first = entry[0], second = entry[1];
    if (first == 0xe51ff004u) return reuse(second, addr, cas);
    if ((first & 0x0f000000u) == 0x0a000000u ||
        (first & 0x0f7ff000u) == 0x051ff000u) return "USB hook conflict";
    if (!resident_prologue(first, second, cas)) return "USB entry unsupported";

    memset(&api, 0, sizeof(api));
    api.magic = NUSB_RESIDENT_MAGIC;
    api.abi = NUSB_RESIDENT_ABI;
    api.state = RESIDENT_INSTALLING;
    memcpy(api.build_id, NUSB_BUILD_ID, sizeof(api.build_id));
    msc_backend_init(&api);
    api.folder_ready = native_fs_ready;
    api.internal_stat = native_fs_internal_stat;
    api.internal_rename = native_fs_internal_rename;
    api.internal_rmdir = native_fs_internal_rmdir;
    api.internal_set_metadata = native_fs_internal_set_metadata;
    api.fattime = native_fs_fattime;
    api.portal_path = native_fs_portal_path;
    api.namespace_changed = native_fs_namespace_changed;
    api.internal_open = native_fs_internal_open;
    api.internal_read = native_fs_internal_read;
    api.internal_write = native_fs_internal_write;
    api.internal_seek = native_fs_internal_seek;
    api.internal_sync = native_fs_internal_sync;
    api.internal_close = native_fs_internal_close;
    api.internal_space = native_fs_internal_space;
    resident_trampoline[0] = first;
    resident_trampoline[1] = second;
    resident_trampoline[3] = addr + 8;
    resident_gate_words[3] = (uint32_t)resident_trampoline;
    resident_gate_words[4] = (uint32_t)&api;
    if (*(volatile uint32_t *)0x10000020u != marker ||
        nl_osvalue(entries, 50) != addr) return "OS 6.4 required";

    nl_set_resident();
    *publisher = true;
    if (!resident_publish(entry, resident_gate_words, first, second)) {
        api.state = RESIDENT_FAILED;
        api.last_error = MSC_BUSY;
        return "USB hook conflict";
    }
    api.last_error = msc_backend_register();
    api.state = api.last_error == MSC_OK ? RESIDENT_READY : RESIDENT_FAILED;
    if (api.state == RESIDENT_FAILED) return last_error(api.last_error);
    active = &api;
    const char *error = native_fs_install(&api);
    if (error) {
        api.state = RESIDENT_FAILED;
        api.last_error = MSC_IO_ERROR;
        return error;
    }
#ifndef NUSB_DIAGNOSTIC
    error = install_shell();
    if (error) {
        api.state = RESIDENT_FAILED;
        api.last_error = MSC_UNSUPPORTED;
    }
#endif
    return error;
}

void resident_foreground(bool foreground) {
    if (active) active->foreground = foreground;
}

ResidentApi *resident_api(void) {
    return active;
}
