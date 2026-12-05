DEBUG ?= FALSE
VERSION ?= dev
COMMIT ?= unknown
STAGE ?= Alpha Testing

GCC := nspire-gcc
LD := nspire-ld
GENZEHN := genzehn
MAKE_PRG := make-prg
HOST_CC ?= cc

TARGET := nconfig
SOURCES := src/main.c src/ui.c src/config.c src/files.c src/startup.c src/ime.c
OBJECTS := $(addprefix build/,$(SOURCES:.c=.o)) build/pinyin/loader.o build/pinyin/options.o \
	build/common/ui.o build/common/draw.o build/common/browser.o build/common/config_path.o build/common/error.o
CPPFLAGS := -DNKITS_VERSION='"$(VERSION)"' -DNKITS_COMMIT='"$(COMMIT)"' \
	-DNKITS_STAGE='"$(STAGE)"'
CFLAGS := -std=gnu99 -Wall -Wextra -marm -ffunction-sections -fdata-sections \
	-Isrc -I.. -I../common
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

$(OBJECTS): Makefile
build/common/ui.o: FORCE

build/src/%.o: src/%.c
	mkdir -p $(dir $@)
	$(GCC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/pinyin/%.o: ../nEdit/pinyin/%.c ../nEdit/pinyin/%.h
	mkdir -p $(dir $@)
	$(GCC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/common/%.o: ../common/%.c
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
		tests/ime/libndls.h Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) -Itests/ime -I.. tests/test_ime.c src/ime.c src/config.c src/files.c \
		../common/browser.c ../common/config_path.c ../nEdit/pinyin/loader.c ../nEdit/pinyin/options.c ../nEdit/src/ime.c -o $@

build/test_ui: tests/test_ui.c tests/ui/libndls.h src/ui.c src/ui.h src/config.c src/config.h src/files.c src/files.h src/startup.c src/startup.h \
		../common/browser.c ../common/browser.h ../common/error.c ../common/error.h ../common/ui.h ../common/draw.h ../common/language.h \
		../common/tests/canvas/libndls.h ../common/tests/canvas/ngc.h ../nEdit/pinyin/options.c ../nEdit/pinyin/options.h Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) -Itests/ui -I../common/tests/canvas -I.. \
		tests/test_ui.c src/config.c src/files.c src/startup.c ../common/browser.c ../common/error.c ../nEdit/pinyin/options.c -o $@

host-test: build/test_config build/test_startup build/test_file_faults build/test_ime build/test_ui
	./build/test_config
	./build/test_startup
	./build/test_file_faults
	./build/test_ime
	./build/test_ui

clean:
	rm -f $(TARGET).elf $(TARGET).tns $(TARGET).tns.zehn
	rm -rf build

-include $(OBJECTS:.o=.d)
