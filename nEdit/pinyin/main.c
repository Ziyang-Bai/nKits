#include "engine.h"

#include <libndls.h>

int main(int argc, char **argv) {
    uintptr_t address = pinyin_argument(argc, argv);
    ImeHost *host;
    if (!address) {
        show_msgbox("nEdit Pinyin " NKITS_VERSION,
            "Install nedit-pinyin.tns beside nedit.tns or nedit-legacy.tns. "
            "Open a document in nEdit and press Flag to switch input methods. "
            "No separate dictionary file is needed.\n"
            NKITS_STAGE " / " NKITS_COMMIT);
        return -1;
    }
    host = (ImeHost *)address;
    /* The synchronous native caller owns this host until pinyin_run returns. */
    return pinyin_run(host);
}
