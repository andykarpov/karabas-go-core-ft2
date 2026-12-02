# Ф0 bench: ft2-clone on kgsdl for the host and for rv32 (../sim/iss).
#   make host     -> ../../build/host/ft2      (voice engine registers; virtual time)
#   make ref      -> ../../build/ref/ft2       (the original float mixer: reference WAV)
#   make rv32     -> ../../build/rv32/ft2.elf / ft2.bin (rv32im, soft float)
# The ft2-clone sources are copied into ../../build/ft2src and edited by ../tools/prep.py (never in this tree).
# Run with nice / -j 3 (the CPU limit of builds).
UP      := ../../upstream/ft2-clone/src
BUILD   := ../../build
FS      := $(BUILD)/ft2src
XPACK   ?= $(HOME)/opt/xpack-riscv-none-elf-gcc-15.2.0-1/bin
CROSS   := $(XPACK)/riscv-none-elf-
ARCH    ?= rv32im_zicsr
OPT     ?= -O2
V       ?= host
NANO    ?= 0

UP_C    := $(shell cd $(UP) && find . -name '*.c' -not -path './rtmidi/*' -not -path '*bin2h*' -not -path './helpdata/*' | sed 's|^\./||' | sort)
KG_C    := kgsdl.c kg_drv.c kg_scen.c kg_pat.c kg_midi.c
INC     := -Isdl -Icompat -I$(FS) -I. -include compat/kg_port.h
WARN    := -w -Wno-incompatible-pointer-types

ifeq ($(V),rv32)
CC      := $(CROSS)gcc -march=$(ARCH) -mabi=ilp32 -mstrict-align   # VexRiscv traps on misaligned accesses
VFLAGS  := -DKG_RV32 -Icompat_rv32 -Ifatfs -ffunction-sections -fdata-sections
PLAT_C  := kg_rv32.c kg_trap.c kg_board.c kg_busy.c syscalls.c kg_fs.c kg_sd.c kg_diskio.c fatfs/ff.c fatfs/ffunicode.c
LDFLAGS := -nostartfiles $(if $(filter 1,$(NANO)),--specs=nano.specs) -Wl,--gc-sections -T link.ld -Wl,-Map,$(BUILD)/rv32/ft2.map
STARTS  := crt0.S
else
CC      := gcc
VFLAGS  := $(if $(filter ref,$(V)),-DKG_REF,-DKG_VMODEL)
PLAT_C  := kg_host.c $(if $(filter ref,$(V)),,kg_vmodel.c)
LDFLAGS :=
STARTS  :=
endif

OD      := $(BUILD)/$(V)/obj
UP_O    := $(addprefix $(OD)/up/,$(UP_C:.c=.o))
KG_O    := $(addprefix $(OD)/kg/,$(KG_C:.c=.o) $(PLAT_C:.c=.o))
MIDI    ?= -DHAS_MIDI   # MIDI in (kg_midi.c): in every object, it changes structs (MIDI= : without, a check)
CFLAGS   = $(OPT) -g $(WARN) $(INC) $(VFLAGS) $(MIDI)

all:
	@echo "make host | ref | rv32"

host ref rv32: $(FS)/.stamp
	$(MAKE) --no-print-directory V=$@ $(BUILD)/$@/ft2$(if $(filter rv32,$@),.bin)

$(FS)/.stamp: ../tools/prep.py $(shell find $(UP) -name '*.[ch]' -not -name '* *' -not -path '* *')
	python3 ../tools/prep.py $(UP) $(FS) && touch $@

# the flags of the last build of this variant: the objects are rebuilt when they change (a -D changes structs)
FLAGS_F := $(OD)/.flags
$(shell mkdir -p $(OD); echo '$(CC) $(CFLAGS)' | cmp -s - $(FLAGS_F) || echo '$(CC) $(CFLAGS)' > $(FLAGS_F))

$(OD)/up/ft2_main.o: VFLAGS += -Dmain=ft2_main
$(OD)/up/%.o: $(FS)/%.c $(FS)/.stamp compat/kg_port.h $(FLAGS_F)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<
$(OD)/kg/%.o: %.c *.h compat/*.h compat/rtmidi/*.h sdl/SDL2/*.h fatfs/*.h $(FLAGS_F)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/$(V)/ft2: $(UP_O) $(KG_O)
	$(CC) -o $@ $^ -lm
$(OD)/crt0.o: crt0.S
	$(CC) -c -o $@ $<
$(BUILD)/rv32/ft2.elf: $(OD)/crt0.o $(UP_O) $(KG_O) link.ld
	$(CC) $(LDFLAGS) -o $@ $(OD)/crt0.o $(UP_O) $(KG_O) -lm
	$(CROSS)size $@
$(BUILD)/rv32/ft2.bin: $(BUILD)/rv32/ft2.elf
	$(CROSS)objcopy -O binary $< $@

.PHONY: all host ref rv32
