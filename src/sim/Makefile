# the Ф0 ISS (see iss.cpp)
iss: iss.cpp sdcard.h kg_vmodel_iss.o
	g++ -O2 -o $@ $< kg_vmodel_iss.o
kg_vmodel_iss.o: ../fw/kg_vmodel.c ../fw/kg_vmix.h
	gcc -O2 -DKG_VMODEL_ISS -c -o $@ $<

# Ф3: the model replayed from an ISS trace + SDRAM snapshot (must equal the ISS --wav)
vreplay: vreplay.c kg_vmodel_iss.o
	gcc -O2 -o $@ $< kg_vmodel_iss.o

# Ф1: the SoC RTL (ft2_tb = ft2_soc + ft2_video) on the pin models of the SDRAM / SRAM: obj_rtl/tb_rtl
CORE ?= VexRiscv_16k2wd
MODS := ../../modules/rtl
RTL := ft2_tb.v ../rtl/ft2_soc.v ../rtl/ft2_voice.v ../rtl/spi_master.v ../rtl/ft2_sdram.v ../rtl/ft2_sram.v ../rtl/ft2_video.v ../rtl/vexriscv/$(CORE).v \
       $(MODS)/ctl/kg_sync.v
obj_rtl/tb_rtl: tb_rtl.cpp sdcard.h $(RTL)
	verilator --cc --exe --build -j 3 -O3 -Wno-fatal -Wno-lint -Wno-style -Wno-MULTIDRIVEN \
	  --top-module ft2_tb -Mdir obj_rtl -o tb_rtl \
	  -CFLAGS "-O2" -MAKEFLAGS "OPT_FAST=-O3 OPT_SLOW=-O1" $(RTL) tb_rtl.cpp >obj_rtl.log 2>&1 || { tail -20 obj_rtl.log; exit 1; }

# test_sdwrite.sh: files into / out of an exFAT image (the firmware's FatFs on the host)
fatimg: fatimg.c ../fw/fatfs/ff.c ../fw/fatfs/ffunicode.c ../fw/fatfs/ffconf.h
	$(CC) -O2 -I../fw/fatfs -o $@ fatimg.c ../fw/fatfs/ff.c ../fw/fatfs/ffunicode.c

# Ф3: the RTL voice engine against the model on an ISS trace + snapshot: obj_voice/tb_voice
obj_voice/tb_voice: tb_voice.cpp ../rtl/ft2_voice.v kg_vmodel_iss.o
	verilator --cc --exe --build -j 3 -O3 -Wno-fatal -Wno-lint -Wno-style --top-module ft2_voice -Mdir obj_voice -o tb_voice \
	  -CFLAGS "-O2" -LDFLAGS "$(abspath kg_vmodel_iss.o)" -MAKEFLAGS "OPT_FAST=-O3 OPT_SLOW=-O1" ../rtl/ft2_voice.v tb_voice.cpp >obj_voice.log 2>&1 || { tail -20 obj_voice.log; exit 1; }

# Ф3: a random trace in the domain of kg_vmix.h for tb_voice (every flag, short loops, the divider, pauses)
vrand: vrand.c kg_vmodel_iss.o
	gcc -O2 -o $@ $< kg_vmodel_iss.o
