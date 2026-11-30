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
	src/encoding.c src/settings.c src/ime.c src/ime_ui.c
SOURCES := $(CORE_SOURCES) src/ui.c
COMMON_OBJECTS := build/common_draw.o build/common_ui.o build/common_association.o \
	build/common_browser.o build/common_error.o
OBJECTS := $(SOURCES:.c=.o) $(COMMON_OBJECTS)
LEGACY_OBJECTS := $(patsubst src/%.c,build/legacy/%.o,$(CORE_SOURCES) src/ui_legacy.c) \
	$(COMMON_OBJECTS)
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
	$(GENZEHN) --input $< --output $@.zehn --name "nEdit-Legacy" --240x320-support true --uses-lcd-blit true
	$(MAKE_PRG) $@.zehn $@
	rm -f $@.zehn

build/test_editor: tests/test_editor.c src/editor.c src/text_buffer.c src/encoding.c $(wildcard src/*.h encoding/*)
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Werror -Isrc \
		tests/test_editor.c src/editor.c src/text_buffer.c src/encoding.c -o $@

build/test_input: tests/test_input.c tests/libndls.h src/input.c src/input.h
	mkdir -p build
	$(HOST_CC) -std=c99 -Wall -Wextra -Werror -Itests -Isrc \
		tests/test_input.c src/input.c -o $@

build/test_app: tests/test_app.c tests/libndls.h src/app.c src/editor.c src/text_buffer.c src/encoding.c $(wildcard src/*.h encoding/*) ../common/error.c ../common/error.h ../common/language.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Werror -Itests -Isrc -I.. \
		tests/test_app.c src/app.c src/editor.c src/text_buffer.c src/encoding.c ../common/error.c -o $@

build/test_ui: tests/test_ui.c tests/ui/libndls.h tests/libndls.h ../common/tests/ngc.h src/ui.c src/ime_ui.c src/editor.c src/text_buffer.c src/encoding.c ../common/draw.c ../common/browser.c $(wildcard src/*.h encoding/*) ../common/association.h ../common/browser.h ../common/draw.h ../common/ui.h ../common/language.h ../version.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
		-Itests/ui -I../common/tests -Isrc -I.. tests/test_ui.c src/ui.c src/ime_ui.c src/editor.c src/text_buffer.c src/encoding.c ../common/draw.c ../common/browser.c \
		-Wl,--gc-sections -o $@

build/test_encoding: tests/test_encoding.c src/editor.c src/text_buffer.c src/encoding.c $(wildcard src/*.h encoding/*)
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Werror -Isrc \
		tests/test_encoding.c src/editor.c src/text_buffer.c src/encoding.c -o $@

build/test_settings: tests/test_settings.c tests/libndls.h src/settings.c src/text_buffer.c src/encoding.c $(wildcard src/*.h encoding/*) ../common/ui.h ../common/language.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
		-Itests -I../common/tests -Isrc -I.. tests/test_settings.c src/settings.c src/text_buffer.c src/encoding.c \
		-Wl,--gc-sections -o $@

host-test: build/test_editor build/test_input build/test_app build/test_ui build/test_encoding build/test_settings
	./build/test_editor
	./build/test_input
	./build/test_app
	./build/test_ui
	./build/test_encoding
	./build/test_settings

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) $(TARGET).elf $(TARGET).tns $(TARGET).tns.zehn
	rm -f $(TARGET)-legacy.elf $(TARGET)-legacy.tns $(TARGET)-legacy.tns.zehn nedit-notices.zip
	rm -rf build

-include $(sort $(OBJECTS:.o=.d) $(LEGACY_OBJECTS:.o=.d))
