DEBUG ?= FALSE
VERSION ?= dev
COMMIT ?= unknown
STAGE ?= Alpha Testing


GCC := nspire-gcc
LD := nspire-ld
GENZEHN := genzehn
MAKE_PRG := make-prg
HOST_CC ?= cc

TARGET := nhex
SOURCES := src/main.c src/app.c src/editor.c src/file_buffer.c src/input.c src/ui.c
COMMON_OBJECTS := build/common_draw.o build/common_ui.o build/common_association.o \
	build/common_editor_keys.o build/common_editor_symbols.o \
	build/common_browser.o build/common_error.o
OBJECTS := $(SOURCES:.c=.o) $(COMMON_OBJECTS)
LEGACY_OBJECTS := $(patsubst src/%.c,build/legacy/%.o,$(filter-out src/ui.c,$(SOURCES)) src/ui_legacy.c) \
	$(COMMON_OBJECTS)
CPPFLAGS := -DNKITS_VERSION='"$(VERSION)"' -DNKITS_COMMIT='"$(COMMIT)"' \
	-DNKITS_STAGE='"$(STAGE)"'

CFLAGS := -std=gnu99 -Wall -Wextra -marm -ffunction-sections -fdata-sections -MMD -MP -Isrc -I..
LDFLAGS := -Wl,--gc-sections
ZEHNFLAGS := --name "nHex" --240x320-support true --uses-lcd-blit true

ifeq ($(DEBUG),TRUE)
CFLAGS += -O0 -g
else
CFLAGS += -Os
endif

.PHONY: all clean host-test FORCE

all: $(TARGET).tns $(TARGET)-legacy.tns
src/ui.o build/legacy/ui_legacy.o: FORCE
$(OBJECTS) $(LEGACY_OBJECTS): Makefile

src/%.o: src/%.c
	$(GCC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/legacy/%.o: src/%.c
	mkdir -p build/legacy
	$(GCC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/common_%.o: ../common/%.c
	mkdir -p build
	$(GCC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJECTS)
	$(LD) $(OBJECTS) -o $@ $(LDFLAGS)

$(TARGET).tns: $(TARGET).elf
	$(GENZEHN) --input $< --output $@.zehn $(ZEHNFLAGS)
	$(MAKE_PRG) $@.zehn $@
	rm -f $@.zehn

$(TARGET)-legacy.elf: $(LEGACY_OBJECTS)
	$(LD) $(LEGACY_OBJECTS) -o $@ $(LDFLAGS) -lnspireio -Wl,--wrap=lcd_blit

$(TARGET)-legacy.tns: $(TARGET)-legacy.elf
	$(GENZEHN) --input $< --output $@.zehn --name "nHex-Legacy" --240x320-support true --uses-lcd-blit true
	$(MAKE_PRG) $@.zehn $@
	rm -f $@.zehn

build/test_core: tests/test_core.c src/editor.c src/file_buffer.c src/editor.h src/file_buffer.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Werror -Isrc \
		tests/test_core.c src/editor.c src/file_buffer.c -o $@

build/test_browser build/test_browser_legacy: ../common/browser_ui.h ../common/repeat.h
build/test_app: ../common/editor_symbols.h ../common/editor_keys.h ../common/repeat.h

build/test_input: tests/test_input.c ../nEdit/tests/libndls.h src/input.c src/input.h ../common/editor_keys.c \
		../common/editor_keys.h ../common/editor_symbols.h ../common/repeat.h ../common/tests/editor_keys.h
	mkdir -p build
	$(HOST_CC) -std=c99 -Wall -Wextra -Werror -I../nEdit/tests -Isrc -I.. \
		tests/test_input.c src/input.c ../common/editor_keys.c -o $@

build/test_app: tests/test_app.c tests/libndls.h src/app.c src/editor.c src/file_buffer.c $(wildcard src/*.h) ../common/error.c ../common/error.h ../common/language.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Werror -Itests -Isrc -I.. \
		tests/test_app.c src/app.c src/editor.c src/file_buffer.c ../common/error.c -o $@

build/test_browser: ../nEdit/tests/test_browser.c tests/ui/ngc.h ../nEdit/tests/ui/libndls.h ../nEdit/tests/libndls.h src/ui.c $(wildcard src/*.h) ../common/browser.c ../common/browser.h ../common/ui.h ../common/information.h ../common/draw.h ../common/tests/ngc.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -DTEST_NHEX -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
		-Itests/ui -I../nEdit/tests/ui -I../common/tests -Isrc -I.. ../nEdit/tests/test_browser.c src/ui.c ../common/browser.c -Wl,--gc-sections -o $@

build/test_browser_legacy: ../nEdit/tests/test_browser.c tests/ui/ngc.h ../nEdit/tests/ui/libndls.h ../nEdit/tests/ui/nspireio/nspireio.h ../nEdit/tests/libndls.h src/ui_legacy.c $(wildcard src/*.h) ../common/browser.c ../common/browser.h ../common/ui.h ../common/information.h ../common/draw.h ../common/tests/ngc.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -DTEST_NHEX -DTEST_LEGACY -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
		-Itests/ui -I../nEdit/tests/ui -I../common/tests -Isrc -I.. ../nEdit/tests/test_browser.c src/ui_legacy.c ../common/browser.c -Wl,--gc-sections -o $@

host-test: build/test_core build/test_input build/test_app build/test_browser build/test_browser_legacy
	./build/test_core
	./build/test_input
	./build/test_app
	./build/test_browser
	./build/test_browser_legacy

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) $(TARGET).elf $(TARGET).tns $(TARGET).tns.zehn
	rm -f $(TARGET)-legacy.elf $(TARGET)-legacy.tns $(TARGET)-legacy.tns.zehn
	rm -rf build

-include $(sort $(OBJECTS:.o=.d) $(LEGACY_OBJECTS:.o=.d))
