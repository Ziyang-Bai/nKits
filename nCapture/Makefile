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

TARGET := ncapture
SOURCES := src/main.c src/app.c src/capture.c
OBJECTS := $(addprefix build/,$(SOURCES:.c=.o)) build/common/resident.o \
	build/common/resident_gate.o build/common/explorer.o build/common/explorer_gate.o \
	build/common/ui.o build/common/draw.o
CPPFLAGS := -DNCAPTURE_RESIDENT -DNKITS_VERSION='"$(VERSION)"' -DNKITS_COMMIT='"$(COMMIT)"' \
	-DNKITS_STAGE='"$(STAGE)"'
CFLAGS := -std=gnu99 -Wall -Wextra -marm -ffunction-sections -fdata-sections \
	-Isrc -I.. -I../common -Ibuild
LDFLAGS := -Wl,--gc-sections
ZEHNFLAGS := --name "nCapture" --240x320-support true --uses-lcd-blit true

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
		Makefile $(wildcard src/*.c src/*.h) ../common/resident.c ../common/resident.h \
		../common/resident_gate.S ../common/explorer.c ../common/explorer.h \
		../common/explorer_gate.S ../common/ui.c ../common/ui.h ../common/repeat.h ../common/language.h \
		../common/information.h \
		../common/draw.c ../common/draw.h ../version.h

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

build/test_capture: tests/test_capture.c src/capture.c src/capture.h
	mkdir -p build
	$(HOST_CC) -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -Isrc \
		tests/test_capture.c src/capture.c -o $@

build/test_screen: tests/test_screen.c tests/libndls.h ../common/resident.c ../common/resident.h ../common/explorer.h
	mkdir -p build
	$(HOST_CC) -std=gnu99 -Wall -Wextra -Werror -Wno-pointer-to-int-cast \
		-Wno-int-to-pointer-cast -ffunction-sections -fdata-sections -Itests \
		tests/test_screen.c -Wl,--gc-sections -o $@

host-test: build/test_capture build/test_screen
	./build/test_capture
	./build/test_screen

clean:
	rm -f $(TARGET).elf $(TARGET).tns $(TARGET).tns.zehn
	rm -rf build

-include $(OBJECTS:.o=.d)
