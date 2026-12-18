CC      := /home/sean/retrofw-dev/sdk-2.3/bin/mipsel-RetroFW-linux-uclibc-gcc
OBJCOPY := /home/sean/retrofw-dev/sdk-2.3/bin/mipsel-RetroFW-linux-uclibc-objcopy
OBJDUMP := /home/sean/retrofw-dev/sdk-2.3/bin/mipsel-RetroFW-linux-uclibc-objdump
SIZE    := /home/sean/retrofw-dev/sdk-2.3/bin/mipsel-RetroFW-linux-uclibc-size

CFLAGS  := -march=mips32 -mtune=mips32 -msoft-float -mno-abicalls -fno-pic -G 0 \
           -ffreestanding -nostdlib -O2 -fno-builtin -fno-strict-aliasing \
           -mno-check-zero-division -Wall -Wextra -I.

LDFLAGS := -T corsair_aux.lds -nostdlib -static -Wl,--gc-sections

OBJS    := crt0.o corsair_aux_main.o corsair_aux_gfx.o corsair_aux_audio.o

all: corsair_aux_fw.h check

crt0.o: crt0.S
	$(CC) $(CFLAGS) -c -o $@ $<

%.o: %.c corsair_aux_proto.h corsair_aux_dma.h corsair_raster_strip.h
	$(CC) $(CFLAGS) -c -o $@ $<

corsair_aux_fw.elf: $(OBJS) corsair_aux.lds
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS) -lgcc
	$(SIZE) $@

corsair_aux_fw.bin: corsair_aux_fw.elf
	$(OBJCOPY) -O binary $< $@
	@ls -l $@

corsair_aux_fw.h: corsair_aux_fw.bin
	python3 -c 'data=open("corsair_aux_fw.bin","rb").read(); \
		open("corsair_aux_fw.h","w").write("/* Auto-generated Corsair+ 330 MHz AUX firmware */\nstatic const uint8_t corsair_aux_fw_bin[] = {\n" + \
		",\n".join("  " + ", ".join(f"0x{b:02x}" for b in data[i:i+16]) for i in range(0,len(data),16)) + \
		f"\n}};\n#define CORSAIR_AUX_FW_SIZE {len(data)}U\n")'

check: corsair_aux_fw.elf
	@echo "=== MIPS32r2 ops (must be 0) ==="
	@$(OBJDUMP) -d $< | grep -cE '\b(ext|ins|seb|seh|wsbh|rotr|rotrv|di|ei|rdhwr)\b' || true
	@echo "=== FPU ops (must be 0) ==="
	@$(OBJDUMP) -d $< | grep -cE '\b(add\.s|mul\.s|div\.s|lwc1|swc1|mtc1|mfc1)\b' || true
	@echo "=== DIV ops (must be 0) ==="
	@$(OBJDUMP) -d $< | grep -cE '\b(div|divu)\b' || true

clean:
	rm -f $(OBJS) corsair_aux_fw.elf corsair_aux_fw.bin corsair_aux_fw.h
