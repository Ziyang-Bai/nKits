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
OBJECTS := build/main.o build/engine.o build/argument.o
HEADERS := engine.h ../src/ime.h ../src/input.h
CPPFLAGS := -DNKITS_VERSION='"$(VERSION)"' -DNKITS_COMMIT='"$(COMMIT)"' \
	-DNKITS_STAGE='"$(STAGE)"'
CFLAGS := -std=gnu99 -Wall -Wextra -marm -ffunction-sections -fdata-sections -Ibuild
LDFLAGS := -Wl,--gc-sections
ZEHNFLAGS := --name "nEdit Pinyin" --240x320-support true --uses-lcd-blit true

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

build/engine.o: build/dictionary.inc
build/main.o: FORCE
$(OBJECTS): $(HEADERS) Makefile

build/%.o: %.c
	mkdir -p build
	$(GCC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJECTS)
	$(LD) $(OBJECTS) -o $@ $(LDFLAGS)

$(TARGET).tns: $(TARGET).elf
	$(GENZEHN) --input $< --output $@.zehn $(ZEHNFLAGS)
	$(MAKE_PRG) $@.zehn $@
	rm -f $@.zehn

build/host_main.o: main.c $(HEADERS) tests/libndls.h Makefile
	mkdir -p build
	$(HOST_CC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror -Itests -Dmain=pinyin_module_main -c main.c -o $@

build/test_pinyin: tests/test_pinyin.c engine.c argument.c $(HEADERS) build/dictionary.inc build/host_main.o Makefile
	mkdir -p build
	$(HOST_CC) $(CPPFLAGS) -std=c99 -O2 -Wall -Wextra -Werror -I. -Ibuild \
		tests/test_pinyin.c engine.c argument.c build/host_main.o -o $@

host-test: build/test_pinyin
	./build/test_pinyin

clean:
	rm -rf build
	rm -f $(TARGET).elf $(TARGET).tns $(TARGET).tns.zehn
