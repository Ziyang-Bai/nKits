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

TARGET := nedit-pinyin
ENGINE := engine.c options.c phrases.c learning.c argument.c
SOURCES := main.c $(ENGINE) system/ime.c system/ime_platform.c system/ime_ui.c
OBJECTS := $(addprefix build/,$(SOURCES:.c=.o)) build/system/ime_gate.o \
	build/common/ui.o build/common/draw.o build/common/browser.o build/common/resident.o \
	build/common/resident_gate.o build/common/explorer.o build/common/explorer_gate.o \
	build/common/config_path.o
HEADERS := engine.h options.h phrases.h learning.h system.h ../src/ime.h ../src/input.h ../src/utf8.h \
	../../common/language.h ../../common/input_symbols.h
CPPFLAGS := -DNKITS_VERSION='"$(VERSION)"' -DNKITS_COMMIT='"$(COMMIT)"' \
	-DNKITS_STAGE='"$(STAGE)"'
CFLAGS := -std=gnu99 -Wall -Wextra -marm -ffunction-sections -fdata-sections \
	-I. -Isystem -I../.. -I../../common -Ibuild
LDFLAGS := -Wl,--gc-sections
ZEHNFLAGS := --name "nEdit Pinyin" --240x320-support true --uses-lcd-blit true
HOST_FLAGS := -std=c99 -D_POSIX_C_SOURCE=200809L -O2 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
	-I. -Isystem -I../.. -I../../common

ifeq ($(DEBUG),TRUE)
CFLAGS += -O0 -g
else
CFLAGS += -Os
endif

.PHONY: all host-test clean FORCE

all: $(TARGET).tns

build/dictionary.inc: tools/generate.py $(wildcard data/*)
	mkdir -p build
	$(PYTHON) tools/generate.py --output $@

build/resident_build.h: ../../common/build_id.py build/dictionary.inc FORCE
	$(PYTHON) ../../common/build_id.py --output $@ --cc '$(GCC)' \
		--flags '$(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $(ZEHNFLAGS)' \
		Makefile $(SOURCES) $(HEADERS) $(wildcard system/*.h system/*.S) \
		tools/generate.py $(wildcard data/*) build/dictionary.inc \
		../../common/resident.c ../../common/resident.h ../../common/resident_gate.S \
		../../common/explorer.c ../../common/explorer.h ../../common/explorer_gate.S \
		../../common/draw.c ../../common/draw.h ../../common/ui.c ../../common/ui.h \
		../../common/information.h ../../common/repeat.h ../../common/browser.c ../../common/browser.h \
		../../common/config_path.c ../../common/config_path.h \
		../../common/language.h ../../version.h

build/engine.o: build/dictionary.inc
build/main.o build/common/ui.o: FORCE
$(OBJECTS): $(HEADERS) Makefile build/resident_build.h

build/%.o: %.c
	mkdir -p $(dir $@)
	$(GCC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/%.o: %.S
	mkdir -p $(dir $@)
	$(GCC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/common/%.o: ../../common/%.c
	mkdir -p $(dir $@)
	$(GCC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/common/%.o: ../../common/%.S
	mkdir -p $(dir $@)
	$(GCC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(TARGET).elf: $(OBJECTS)
	$(LD) $(OBJECTS) -o $@ $(LDFLAGS)

$(TARGET).tns: $(TARGET).elf
	$(GENZEHN) --input $< --output $@.zehn $(ZEHNFLAGS)
	$(MAKE_PRG) $@.zehn $@
	rm -f $@.zehn

build/host_main.o: main.c $(HEADERS) tests/libndls.h ../../common/browser.h ../../common/config_path.h Makefile
	mkdir -p build
	$(HOST_CC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror -Itests -I../.. \
		-Dmain=pinyin_module_main -D_exit=pinyin_module_exit -c main.c -o $@

build/test_pinyin: tests/test_pinyin.c $(ENGINE) $(HEADERS) build/dictionary.inc build/host_main.o \
		../../common/browser.c ../../common/browser.h ../../common/config_path.c ../../common/config_path.h \
		../../common/resident.h tests/system/libndls.h Makefile
	mkdir -p build
	$(HOST_CC) $(CPPFLAGS) $(HOST_FLAGS) -Itests/system -Ibuild \
		tests/test_pinyin.c $(ENGINE) ../../common/browser.c ../../common/config_path.c build/host_main.o -o $@

build/test_system: tests/test_system.c system/ime.c system/ime_platform.h system/ime_ui.h \
		$(HEADERS) $(ENGINE) build/dictionary.inc build/host_main.o \
		../../common/draw.c ../../common/draw.h ../../common/ui.h ../../common/information.h ../../common/resident.h \
		../../common/browser.c ../../common/browser.h \
		../../common/config_path.c ../../common/config_path.h \
		../../common/tests/canvas/ngc.h tests/system/libndls.h tests/system/resident_build.h Makefile
	mkdir -p build
	$(HOST_CC) $(CPPFLAGS) $(HOST_FLAGS) -Itests/system -I../../common/tests/canvas -Ibuild \
		tests/test_system.c system/ime.c ../../common/draw.c ../../common/browser.c ../../common/config_path.c $(ENGINE) \
		build/host_main.o -Wl,--gc-sections -o $@

build/test_system_ui: tests/test_system_ui.c system/ime_ui.c system/ime_ui.h \
		../../common/ui.h ../../common/information.h ../../common/draw.h ../../common/draw.c ../../common/resident.h \
		../../common/tests/canvas/ngc.h ../src/ime.h ../src/input.h \
		tests/system/libndls.h Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) -Itests/system -I../../common/tests/canvas \
		tests/test_system_ui.c system/ime_ui.c ../../common/draw.c -Wl,--gc-sections -o $@

build/test_platform: tests/test_platform.c system/ime_platform.c system/ime_platform.h ../../common/input_symbols.h \
		../../common/resident.h tests/system/libndls.h Makefile
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) -Itests/system -D_DEFAULT_SOURCE -no-pie \
		-Wno-pointer-to-int-cast tests/test_platform.c system/ime_platform.c -Wl,--gc-sections -o $@

host-test: build/test_pinyin build/test_system build/test_system_ui build/test_platform
	./build/test_pinyin
	./build/test_system
	./build/test_system_ui
	./build/test_platform

clean:
	rm -rf build
	rm -f $(TARGET).elf $(TARGET).tns $(TARGET).tns.zehn

-include $(OBJECTS:.o=.d)
