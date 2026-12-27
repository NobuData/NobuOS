# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
# NobuOS.  Any m68k GNU toolchain works, e.g. CROSS=m68k-elf- GCCVER=
CROSS  ?= m68k-linux-gnu-
GCCVER ?= -14
CC     := $(CROSS)gcc$(GCCVER)
B      ?= build

# Fault injection for testing the test, e.g.
#   make B=build/bad FAULT_ADDR=0x2A1234 FAULT_BITS=0x0400 [FAULT_PASS=n]
#   make B=build/low FAULT_LOW=0x0001
DEFS   := $(if $(FAULT_ADDR),-DFAULT_ADDR=$(FAULT_ADDR)UL -DFAULT_BITS=$(FAULT_BITS) -DFAULT_PASS=$(or $(FAULT_PASS),1))
comma  := ,
ADEFS  := $(if $(FAULT_LOW),-Wa$(comma)--defsym$(comma)FAULT_LOW=$(FAULT_LOW))

ARCH   := -m68000 -fno-pic -no-pie -fno-leading-underscore
CFLAGS := $(ARCH) -std=gnu11 -O2 -flto -fomit-frame-pointer -ffreestanding \
          -fno-stack-protector -fno-tree-loop-distribute-patterns \
          -fno-asynchronous-unwind-tables --param=min-pagesize=0 -Wall -Wextra
AFLAGS := $(ARCH) -Wa,--register-prefix-optional
OBJS   := $(addprefix $(B)/,boot.o video.o memtest.o ramtest.o)

$(B)/nobuos.img: $(B)/nobuos.elf
	$(CROSS)objcopy -O binary -j .text --gap-fill 0xFF --pad-to 0xE40000 $< $@
	@$(CROSS)size $<

# libgcc is deliberately not linked: distributions build it for the 68020.
$(B)/nobuos.elf: $(OBJS) src/rom.ld
	$(CC) $(CFLAGS) -nostdlib -static -Wl,--build-id=none,-z,noexecstack -T src/rom.ld -o $@ $(OBJS)

$(B)/%.o: src/%.s src/hw.inc build/tables.inc | $(B)
	$(CC) $(AFLAGS) $(ADEFS) -c $< -o $@

$(B)/%.o: src/%.c | $(B)
	$(CC) $(CFLAGS) $(DEFS) -c $< -o $@
	@# Fail if the flags ever let a post-68000 instruction through.
	$(CC) $(CFLAGS) $(DEFS) -fno-lto -S $< -o $(B)/$*.lst
	$(CROSS)as -m68000 $(B)/$*.lst -o /dev/null

build/tables.inc: tools/mktables.py tools/font8x8.txt tools/font8x16.txt
	python3 $<

$(B):
	mkdir -p $@

run: $(B)/nobuos.img
	hatari --machine ste --memsize 4 --tos $< --patch-tos off

clean:
	rm -rf build
.PHONY: run clean
