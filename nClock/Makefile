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

TARGET := nclock
SOURCES := src/main.c src/app.c src/clock.c src/ui.c src/power.c
OBJECTS := $(addprefix build/,$(SOURCES:.c=.o)) build/common/resident.o \
	build/common/resident_gate.o build/common/explorer.o build/common/explorer_gate.o \
	build/common/ui.o build/common/draw.o build/common/config_path.o build/common/browser.o
CPPFLAGS := -DNKITS_VERSION='"$(VERSION)"' -DNKITS_COMMIT='"$(COMMIT)"' \
	-DNKITS_STAGE='"$(STAGE)"'
CFLAGS := -std=gnu99 -Wall -Wextra -marm -ffunction-sections -fdata-sections \
	-Isrc -I.. -I../common -Ibuild
LDFLAGS := -Wl,--gc-sections
ZEHNFLAGS := --name "nClock" --240x320-support true --uses-lcd-blit true

ifeq ($(DEBUG),TRUE)
CFLAGS += -O0 -g
else
CFLAGS += -Os
endif

.PHONY: all clean host-test device-test diagnostic FORCE

all: $(TARGET).tns

build/resident_build.h: ../common/build_id.py FORCE
	$(PYTHON) ../common/build_id.py --output $@ --cc '$(GCC)' \
		--flags '$(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $(ZEHNFLAGS)' \
		Makefile $(wildcard src/*.c src/*.h) ../common/resident.c ../common/resident.h \
		../common/resident_gate.S ../common/explorer.c ../common/explorer.h \
		../common/explorer_gate.S ../common/ui.c ../common/ui.h ../common/language.h \
		../common/information.h ../common/repeat.h \
		../common/draw.c ../common/draw.h ../common/config_path.c ../common/config_path.h \
		../common/browser.c ../common/browser.h ../version.h

$(OBJECTS): build/resident_build.h

build/src/%.o: src/%.c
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

build/test_clock: tests/test_clock.c src/clock.c src/clock.h
	mkdir -p build
	$(HOST_CC) -std=c99 -Wall -Wextra -Werror -Isrc tests/test_clock.c src/clock.c -o $@

build/test_config: tests/test_config.c src/clock.c src/clock.h ../common/config_path.c ../common/config_path.h ../common/browser.c ../common/browser.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -Isrc -I../common \
		tests/test_config.c src/clock.c ../common/config_path.c ../common/browser.c -o $@

host-test: build/test_clock build/test_config
	./build/test_clock
	./build/test_config

build/test_ui_irq.o: tests/test_ui_irq.c src/ui.h src/clock.h
	mkdir -p build
	$(GCC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/test_ui_irq.elf: build/test_ui_irq.o $(filter-out build/src/main.o build/src/app.o,$(OBJECTS))
	$(LD) $^ -o $@ $(LDFLAGS)

build/test_ui_irq.tns: build/test_ui_irq.elf
	$(GENZEHN) --input $< --output $@.zehn $(ZEHNFLAGS)
	$(MAKE_PRG) $@.zehn $@
	rm -f $@.zehn

device-test: build/test_ui_irq.tns

diagnostic:
	$(MAKE) -C tools DEBUG="$(DEBUG)" VERSION="$(VERSION)" COMMIT="$(COMMIT)" STAGE="$(STAGE)"

clean:
	$(MAKE) -C tools clean
	rm -f $(TARGET).elf $(TARGET).tns $(TARGET).tns.zehn
	rm -rf build

-include $(OBJECTS:.o=.d) build/test_ui_irq.d
