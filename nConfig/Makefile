DEBUG ?= FALSE
VERSION ?= dev
COMMIT ?= unknown
STAGE ?= Alpha Testing

GCC := nspire-gcc
LD := nspire-ld
GENZEHN := genzehn
MAKE_PRG := make-prg
HOST_CC ?= cc
PYTHON ?= python3

TARGET := nconfig
SOURCES := src/main.c src/ui.c src/config.c src/files.c src/startup.c src/ime.c src/save.c src/power.c src/settings.c \
	src/documents.c src/open_file.c src/file_tools.c src/quick.c src/phrases.c
OBJECTS := $(addprefix build/,$(SOURCES:.c=.o)) build/src/documents_gate.o build/pinyin/loader.o build/pinyin/options.o build/pinyin/phrases.o \
	build/common/resident.o build/common/resident_gate.o build/common/explorer.o build/common/explorer_gate.o \
	build/common/ui.o build/common/draw.o build/common/browser.o build/common/config_path.o build/common/error.o build/common/settings_menu.o
CPPFLAGS := -DNKITS_VERSION='"$(VERSION)"' -DNKITS_COMMIT='"$(COMMIT)"' \
	-DNKITS_STAGE='"$(STAGE)"'
CFLAGS := -std=gnu99 -Wall -Wextra -marm -ffunction-sections -fdata-sections \
	-Isrc -I.. -I../common -Ibuild
LDFLAGS := -Wl,--gc-sections
ZEHNFLAGS := --name "nConfig" --240x320-support true --uses-lcd-blit true
HOST_FLAGS := -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -Isrc -I../common

ifeq ($(DEBUG),TRUE)
CFLAGS += -O0 -g
else
CFLAGS += -Os
endif

.PHONY: all clean host-test FORCE

all: $(TARGET).tns

build/resident_build.h: ../common/build_id.py FORCE
	$(PYTHON) ../common/build_id.py --output $@ --cc '$(GCC)' \
		--flags '$(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $(ZEHNFLAGS)' \
		Makefile $(wildcard src/*.c src/*.h src/*.S) ../nEdit/pinyin/loader.c ../nEdit/pinyin/loader.h \
		../nEdit/pinyin/options.c ../nEdit/pinyin/options.h ../common/resident.c ../common/resident.h \
		../nEdit/pinyin/phrases.c ../nEdit/pinyin/phrases.h ../nEdit/src/utf8.h \
		../common/resident_gate.S ../common/explorer.c ../common/explorer.h ../common/explorer_gate.S \
		../common/ui.c ../common/ui.h ../common/repeat.h ../common/language.h ../common/draw.c ../common/draw.h \
		../common/information.h \
		../common/settings_menu.c ../common/settings_menu.h \
		../common/config_path.c ../common/config_path.h ../common/browser.c ../common/browser.h \
		../common/error.c ../common/error.h ../version.h

$(OBJECTS): build/resident_build.h

$(OBJECTS): Makefile
build/common/ui.o: FORCE

build/src/%.o: src/%.c
	mkdir -p $(dir $@)
	$(GCC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/src/%.o: src/%.S
	mkdir -p $(dir $@)
	$(GCC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/pinyin/%.o: ../nEdit/pinyin/%.c ../nEdit/pinyin/%.h
	mkdir -p $(dir $@)
	$(GCC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/common/%.o: ../common/%.c
	mkdir -p $(dir $@)
	$(GCC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/common/%.o: ../common/%.S
	mkdir -p $(dir $@)
	$(GCC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(TARGET).elf: $(OBJECTS)
	$(LD) $(OBJECTS) -o $@ $(LDFLAGS)

$(TARGET).tns: $(TARGET).elf
	$(GENZEHN) --input $< --output $@.zehn $(ZEHNFLAGS)
	$(MAKE_PRG) $@.zehn $@
	rm -f $@.zehn

build/test_config: tests/test_config.c src/config.c src/config.h src/files.c src/files.h ../common/browser.c ../common/browser.h Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) tests/test_config.c src/config.c src/files.c ../common/browser.c -o $@

build/test_startup: tests/test_startup.c src/startup.c src/startup.h src/files.c src/files.h ../common/browser.c ../common/browser.h Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) tests/test_startup.c src/startup.c src/files.c ../common/browser.c -o $@

build/files_faults.o: src/files.c src/files.h tests/file_faults.h Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) -include tests/file_faults.h -c src/files.c -o $@

build/test_file_faults: tests/test_file_faults.c tests/file_faults.c tests/file_faults.h build/files_faults.o src/startup.c src/startup.h ../common/browser.c ../common/browser.h Makefile
	$(HOST_CC) $(HOST_FLAGS) tests/test_file_faults.c tests/file_faults.c src/startup.c ../common/browser.c build/files_faults.o -o $@

build/test_ime: tests/test_ime.c src/ime.c src/ime.h src/config.c src/config.h src/files.c src/files.h \
		../common/browser.c ../common/browser.h ../common/config_path.c ../common/config_path.h ../nEdit/pinyin/loader.c ../nEdit/pinyin/loader.h \
		../nEdit/pinyin/system.h ../nEdit/pinyin/options.c ../nEdit/pinyin/options.h ../nEdit/src/ime.c $(wildcard ../nEdit/src/*.h) \
		../nEdit/pinyin/phrases.c ../nEdit/pinyin/phrases.h tests/ime/libndls.h Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) -Itests/ime -I.. tests/test_ime.c src/ime.c src/config.c src/files.c \
		../common/browser.c ../common/config_path.c ../nEdit/pinyin/loader.c ../nEdit/pinyin/options.c ../nEdit/pinyin/phrases.c ../nEdit/src/ime.c -o $@

build/test_open_file: tests/test_open_file.c tests/open_file/libndls.h src/open_file.c src/open_file.h ../common/resident.h \
		src/config.c src/config.h src/files.c src/files.h ../common/browser.c ../common/browser.h ../common/config_path.c ../common/config_path.h Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) -Itests/open_file tests/test_open_file.c src/open_file.c src/config.c src/files.c \
		../common/browser.c ../common/config_path.c -o $@

TOOL_HEADERS := src/quick.h src/ui.h src/files.h tests/ui/libndls.h ../common/resident.h ../common/ui.h ../common/draw.h \
		../common/browser.h ../common/config_path.h ../common/tests/canvas/keys.h ../common/tests/canvas/libndls.h ../common/tests/canvas/ngc.h
TOOL_SOURCES := src/files.c ../common/browser.c ../common/config_path.c

build/test_file_tools: tests/test_file_tools.c src/file_tools.c src/file_tools.h src/open_file.h $(TOOL_HEADERS) $(TOOL_SOURCES) Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) -Itests/ui -I../common/tests/canvas -I.. tests/test_file_tools.c $(TOOL_SOURCES) -o $@

build/test_quick: tests/test_quick.c src/quick.c tests/save/resident_build.h ../common/settings_menu.h ../common/repeat.h \
		src/settings.c src/settings.h src/config.c src/config.h $(TOOL_HEADERS) $(TOOL_SOURCES) Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) -Itests/ui -I../common/tests/canvas -Itests/save -I.. tests/test_quick.c src/settings.c src/config.c $(TOOL_SOURCES) -o $@

build/test_ui: tests/test_ui.c tests/ui/libndls.h src/ui.c src/ui.h src/save.h src/power.h src/documents.h src/config.c src/config.h src/files.c src/files.h src/startup.c src/startup.h \
		src/quick.h src/phrases.h \
		../common/browser.c ../common/browser.h ../common/error.c ../common/error.h ../common/ui.h ../common/draw.h ../common/language.h \
		../common/information.h ../common/repeat.h ../common/tests/canvas/keys.h ../common/config_path.c ../common/config_path.h \
		../common/tests/canvas/libndls.h ../common/tests/canvas/ngc.h ../nEdit/pinyin/options.c ../nEdit/pinyin/options.h Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) -Itests/ui -I../common/tests/canvas -I.. \
		tests/test_ui.c src/config.c src/files.c src/startup.c ../common/browser.c ../common/config_path.c ../common/error.c ../nEdit/pinyin/options.c -o $@

build/test_save: tests/test_save.c tests/save_fixture.h tests/save/libndls.h tests/save/resident_build.h src/save.c src/save.h src/settings.c src/settings.h \
		src/config.c src/config.h src/files.c src/files.h ../common/resident.h \
		../common/browser.c ../common/browser.h ../common/config_path.c ../common/config_path.h Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) -D_GNU_SOURCE -Itests/save -I.. tests/test_save.c src/settings.c src/config.c src/files.c \
		../common/browser.c ../common/config_path.c -o $@

build/test_power: tests/test_power.c tests/save/libndls.h tests/save/resident_build.h src/power.c src/power.h src/settings.c src/settings.h \
		src/config.c src/config.h src/files.c src/files.h ../common/resident.h ../common/settings_menu.h \
		../common/browser.c ../common/browser.h ../common/config_path.c ../common/config_path.h Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) -D_GNU_SOURCE -Itests/save -I.. tests/test_power.c src/settings.c src/config.c src/files.c \
		../common/browser.c ../common/config_path.c -o $@

build/test_main: tests/test_main.c tests/save_fixture.h tests/save/libndls.h tests/save/resident_build.h \
		src/quick.h \
		src/main.c src/ui.h src/ime.h src/power.h src/documents.h src/save.c src/save.h src/settings.c src/settings.h src/config.c src/config.h src/files.c src/files.h \
		../common/resident.h ../common/language.h ../common/browser.c ../common/browser.h ../common/config_path.c ../common/config_path.h Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) -D_GNU_SOURCE -Itests/save -I.. tests/test_main.c src/settings.c src/config.c src/files.c \
		../common/browser.c ../common/config_path.c -o $@

host-test: build/test_config build/test_startup build/test_file_faults build/test_ime build/test_save build/test_power \
		build/test_open_file build/test_file_tools build/test_quick build/test_main build/test_ui
	./build/test_config
	./build/test_startup
	./build/test_file_faults
	./build/test_ime
	./build/test_save
	./build/test_power
	./build/test_open_file
	./build/test_file_tools
	./build/test_quick
	./build/test_main
	./build/test_ui

clean:
	rm -f $(TARGET).elf $(TARGET).tns $(TARGET).tns.zehn
	rm -rf build

-include $(OBJECTS:.o=.d)
