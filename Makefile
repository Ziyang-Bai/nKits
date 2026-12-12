HOST_CC ?= cc

VERSION ?= dev
COMMIT ?= unknown
STAGE ?= Alpha Testing

.PHONY: all test clean

all:
	$(MAKE) -C nHex VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C nEdit VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C nEdit/pinyin VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C nUSB VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C nUSB/tools VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C nClock VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C nClock/tools VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C nCapture VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C nProtect VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C nHide VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C nConfig VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C ThemeEditor VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C TaskManager VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C nTexts VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"
	$(MAKE) -C nSee VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"

build/test_draw: common/tests/test_draw.c common/tests/ngc.h common/draw.c common/draw.h
	mkdir -p build
	$(HOST_CC) -std=c99 -Wall -Wextra -Werror -Icommon/tests -Icommon \
		common/tests/test_draw.c common/draw.c -o $@

build/test_association: common/tests/test_association.c common/tests/association/libndls.h common/tests/ngc.h common/association.c common/association.h common/ui.h common/draw.h common/language.h
	mkdir -p build
	$(HOST_CC) -std=c99 -Wall -Wextra -Werror -Icommon/tests/association -Icommon/tests -Icommon \
		common/tests/test_association.c common/association.c -o $@

build/test_browser: common/tests/test_browser.c common/browser.c common/browser.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -Icommon \
		common/tests/test_browser.c common/browser.c -o $@

build/test_config_path: common/tests/test_config_path.c common/config_path.c common/config_path.h common/browser.c common/browser.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -Icommon \
		common/tests/test_config_path.c common/config_path.c common/browser.c -Wl,--wrap=mkdir -o $@

build/test_error: common/tests/test_error.c common/error.c common/error.h common/language.h
	mkdir -p build
	$(HOST_CC) -std=c99 -Wall -Wextra -Werror -Icommon \
		common/tests/test_error.c common/error.c -o $@

build/test_input build/test_canvas: common/repeat.h
build/test_canvas: common/tests/canvas/keys.h
build/test_canvas: nUSB/src/trash.h nUSB/src/input.h nUSB/src/browser.h nUSB/src/fileops.h nEdit/src/ime_ui.h nEdit/src/ime.h nEdit/src/input.h
build/test_canvas: common/tests/test_canvas.c common/tests/canvas/ui.c common/tests/canvas/ngc.h common/tests/canvas/libndls.h common/ui.c common/ui.h common/information.h common/draw.c common/draw.h common/language.h common/resident.h ThemeEditor/src/ui.c ThemeEditor/src/ui.h nUSB/src/ui.c nUSB/src/ui.h nUSB/src/app.h nUSB/src/language.c nUSB/src/language.h nUSB/src/text.c nUSB/src/text.h version.h
	mkdir -p build
	$(HOST_CC) -std=c99 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
		-Icommon/tests/canvas -I. -Icommon common/tests/test_canvas.c common/tests/canvas/ui.c \
		ThemeEditor/src/ui.c nUSB/src/ui.c nUSB/src/language.c nUSB/src/text.c common/draw.c -Wl,--gc-sections -o $@

build/test_input: common/tests/test_input.c common/tests/canvas/ui.c common/tests/canvas/ngc.h common/tests/canvas/libndls.h common/ui.c common/ui.h common/information.h common/draw.c common/draw.h common/language.h version.h
	mkdir -p build
	$(HOST_CC) -std=c99 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
		-Icommon/tests/canvas -I. -Icommon common/tests/test_input.c common/tests/canvas/ui.c \
		common/draw.c -Wl,--gc-sections -o $@

build/test_settings_menu: common/tests/test_settings_menu.c common/tests/settings_menu/libndls.h common/settings_menu.c common/settings_menu.h common/resident.h common/language.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Icommon/tests/settings_menu -Icommon \
		common/tests/test_settings_menu.c common/settings_menu.c -o $@

test: build/test_draw build/test_association build/test_browser build/test_config_path build/test_error build/test_canvas build/test_input build/test_settings_menu
	./build/test_draw
	./build/test_association
	./build/test_browser
	./build/test_config_path
	./build/test_error
	./build/test_canvas
	./build/test_input
	./build/test_settings_menu
	$(MAKE) -C nHex host-test
	$(MAKE) -C nEdit host-test
	$(MAKE) -C nEdit/pinyin host-test
	$(MAKE) -C nUSB host-test
	$(MAKE) -C nUSB/tools host-test
	$(MAKE) -C nClock host-test
	$(MAKE) -C nCapture host-test
	$(MAKE) -C nProtect host-test
	$(MAKE) -C ThemeEditor host-test
	$(MAKE) -C nConfig host-test
	$(MAKE) -C TaskManager host-test
	$(MAKE) -C nTexts host-test
	$(MAKE) -C nSee host-test

clean:
	$(MAKE) -C nHex clean
	$(MAKE) -C nEdit clean
	$(MAKE) -C nUSB/tools clean
	$(MAKE) -C nEdit/pinyin clean
	$(MAKE) -C nUSB clean
	$(MAKE) -C nClock clean
	$(MAKE) -C nCapture clean
	$(MAKE) -C nProtect clean
	$(MAKE) -C nHide clean
	$(MAKE) -C nConfig clean
	$(MAKE) -C ThemeEditor clean
	$(MAKE) -C TaskManager clean
	$(MAKE) -C nTexts clean
	$(MAKE) -C nSee clean
	rm -f build/test_draw build/test_association build/test_browser build/test_config_path build/test_error build/test_canvas build/test_input build/test_settings_menu
