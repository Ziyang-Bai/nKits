DEBUG ?= FALSE
VERSION ?= dev
COMMIT ?= unknown
STAGE ?= Alpha Testing


GCC := nspire-gcc
LD := nspire-ld
GENZEHN := genzehn
MAKE_PRG := make-prg
HOST_CC ?= cc

TARGET := nedit
CORE_SOURCES := src/main.c src/app.c src/editor.c src/text_buffer.c src/input.c \
	src/encoding.c src/settings.c src/ime.c src/ime_ui.c src/menu.c
SOURCES := $(CORE_SOURCES) src/ui.c
COMMON_OBJECTS := build/common_draw.o build/common_ui.o build/common_association.o \
	build/common_editor_keys.o build/common_editor_symbols.o \
	build/common_browser.o build/common_config_path.o build/common_error.o build/pinyin_loader.o
OBJECTS := $(SOURCES:.c=.o) $(COMMON_OBJECTS)
LEGACY_OBJECTS := $(patsubst src/%.c,build/legacy/%.o,$(SOURCES) src/ui_legacy.c) \
	$(COMMON_OBJECTS)
IME_PROBE_OBJECTS := build/ime_probe.o build/ime_probe_gate.o
CPPFLAGS := -DNKITS_VERSION='"$(VERSION)"' -DNKITS_COMMIT='"$(COMMIT)"' \
	-DNKITS_STAGE='"$(STAGE)"'

CFLAGS := -std=gnu99 -Wall -Wextra -marm -ffunction-sections -fdata-sections -MMD -MP -Isrc -I..
LDFLAGS := -Wl,--gc-sections
ZEHNFLAGS := --name "nEdit" --240x320-support true --uses-lcd-blit true

ifeq ($(DEBUG),TRUE)
CFLAGS += -O0 -g
else
CFLAGS += -Os
endif

.PHONY: all clean host-test ime-probe FORCE

all: $(TARGET).tns $(TARGET)-legacy.tns
src/menu.o build/legacy/menu.o: FORCE
build/legacy/menu.o build/legacy/ui.o build/legacy/ui_legacy.o: CPPFLAGS += -DNEDIT_LEGACY
$(OBJECTS) $(LEGACY_OBJECTS) $(IME_PROBE_OBJECTS): Makefile

src/%.o: src/%.c
	$(GCC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/legacy/%.o: src/%.c
	mkdir -p build/legacy
	$(GCC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/common_%.o: ../common/%.c
	mkdir -p build
	$(GCC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/pinyin_loader.o: pinyin/loader.c pinyin/loader.h pinyin/system.h pinyin/options.h
	mkdir -p build
	$(GCC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJECTS)
	$(LD) $(OBJECTS) -o $@ $(LDFLAGS)

$(TARGET).tns: $(TARGET).elf
	$(GENZEHN) --input $< --output $@.zehn $(ZEHNFLAGS)
	$(MAKE_PRG) $@.zehn $@
	rm -f $@.zehn

$(TARGET)-legacy.elf: $(LEGACY_OBJECTS)
	$(LD) $(LEGACY_OBJECTS) -o $@ $(LDFLAGS) -lnspireio -Wl,--wrap=nio_vram_pixel_set

$(TARGET)-legacy.tns: $(TARGET)-legacy.elf
	$(GENZEHN) --input $< --output $@.zehn --name "nEdit-Legacy" --240x320-support true --uses-lcd-blit true
	$(MAKE_PRG) $@.zehn $@
	rm -f $@.zehn

build/ime_probe.o: tools/ime_probe.c
	mkdir -p build
	$(GCC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/ime_probe_gate.o: tools/ime_probe.S
	mkdir -p build
	$(GCC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

ime-probe.elf: $(IME_PROBE_OBJECTS)
	$(LD) $(IME_PROBE_OBJECTS) -o $@ $(LDFLAGS)

ime-probe.tns: ime-probe.elf
	$(GENZEHN) --input $< --output $@.zehn --name "IME-Probe" --240x320-support true --uses-lcd-blit true
	$(MAKE_PRG) $@.zehn $@
	rm -f $@.zehn

ime-probe: ime-probe.tns

build/test_editor: tests/test_editor.c src/editor.c src/text_buffer.c src/encoding.c $(wildcard src/*.h encoding/*)
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Werror -Isrc \
		tests/test_editor.c src/editor.c src/text_buffer.c src/encoding.c -o $@

build/test_ui build/test_browser build/test_browser_legacy: ../common/browser_ui.h ../common/editor_keys.h
build/test_ui build/test_browser build/test_browser_legacy build/test_app: ../common/editor_symbols.h ../common/repeat.h
build/test_browser build/test_browser_legacy: ../common/editor_symbols.c src/menu.c
build/test_ui build/test_browser build/test_browser_legacy build/test_app: ../common/input_symbols.h

build/test_input: tests/test_input.c tests/libndls.h src/input.c src/input.h ../common/editor_keys.c \
		../common/editor_keys.h ../common/editor_symbols.h ../common/repeat.h ../common/tests/editor_keys.h
	mkdir -p build
	$(HOST_CC) -std=c99 -Wall -Wextra -Werror -Itests -Isrc -I.. \
		tests/test_input.c src/input.c ../common/editor_keys.c -o $@

build/test_app: pinyin/loader.h pinyin/engine.h pinyin/learning.h pinyin/phrases.h
build/test_app: tests/test_app.c tests/libndls.h src/app.c src/editor.c src/text_buffer.c src/encoding.c $(wildcard src/*.h encoding/*) pinyin/system.h pinyin/options.h ../common/error.c ../common/error.h ../common/language.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Werror -Itests -Isrc -I.. \
		tests/test_app.c src/app.c src/editor.c src/text_buffer.c src/encoding.c ../common/error.c -o $@

build/test_ui: tests/test_ui.c tests/ui/libndls.h tests/libndls.h ../common/tests/ngc.h src/ui.c src/ime_ui.c src/editor.c src/text_buffer.c src/encoding.c ../common/draw.c ../common/browser.c $(wildcard src/*.h encoding/*) ../common/association.h ../common/browser.h ../common/draw.h ../common/ui.h ../common/information.h ../common/language.h ../version.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
		-Itests/ui -I../common/tests -Isrc -I.. tests/test_ui.c src/ui.c src/ime_ui.c src/editor.c src/text_buffer.c src/encoding.c ../common/draw.c ../common/browser.c \
		-Wl,--gc-sections -o $@

build/test_encoding: tests/test_encoding.c src/editor.c src/text_buffer.c src/encoding.c $(wildcard src/*.h encoding/*)
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Werror -Isrc \
		tests/test_encoding.c src/editor.c src/text_buffer.c src/encoding.c -o $@

build/test_settings: tests/test_settings.c tests/libndls.h src/settings.c src/text_buffer.c src/encoding.c $(wildcard src/*.h encoding/*) ../common/ui.h ../common/information.h ../common/language.h ../common/config_path.c ../common/config_path.h ../common/browser.c ../common/browser.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
		-Itests -I../common/tests -Isrc -I.. tests/test_settings.c src/settings.c src/text_buffer.c src/encoding.c ../common/config_path.c ../common/browser.c \
		-Wl,--gc-sections -o $@

build/test_browser: tests/test_browser.c tests/ui/libndls.h tests/libndls.h src/ui.c $(wildcard src/*.h) ../common/browser.c ../common/browser.h ../common/ui.h ../common/information.h ../common/draw.h ../common/tests/ngc.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
		-Itests/ui -I../common/tests -Isrc -I.. tests/test_browser.c src/ui.c src/menu.c ../common/browser.c ../common/editor_symbols.c -Wl,--gc-sections -o $@

build/test_browser_legacy: tests/test_browser.c tests/ui/libndls.h tests/ui/nspireio/nspireio.h tests/libndls.h src/ui.c src/ui_legacy.c $(wildcard src/*.h) ../common/browser.c ../common/browser.h ../common/ui.h ../common/information.h ../common/draw.h ../common/tests/ngc.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -DTEST_LEGACY -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
		-DNEDIT_LEGACY -Itests/ui -I../common/tests -Isrc -I.. tests/test_browser.c src/ui.c src/ui_legacy.c src/menu.c ../common/browser.c ../common/editor_symbols.c -Wl,--gc-sections -o $@

host-test: build/test_editor build/test_input build/test_app build/test_ui build/test_encoding build/test_settings build/test_browser build/test_browser_legacy
	./build/test_editor
	./build/test_input
	./build/test_app
	./build/test_ui
	./build/test_encoding
	./build/test_settings
	./build/test_browser
	./build/test_browser_legacy

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) $(TARGET).elf $(TARGET).tns $(TARGET).tns.zehn
	rm -f $(TARGET)-legacy.elf $(TARGET)-legacy.tns $(TARGET)-legacy.tns.zehn nedit-notices.zip
	rm -f ime-probe.elf ime-probe.tns ime-probe.tns.zehn
	rm -rf build

-include $(sort $(OBJECTS:.o=.d) $(LEGACY_OBJECTS:.o=.d) $(IME_PROBE_OBJECTS:.o=.d))
