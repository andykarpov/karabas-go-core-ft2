# the Ф0 ISS (see iss.cpp)
iss: iss.cpp sdcard.h ../fw/kg_vmodel.c ../fw/kg_vmix.h
	gcc -O2 -DKG_VMODEL_ISS -c -o kg_vmodel_iss.o ../fw/kg_vmodel.c
	g++ -O2 -o $@ $< kg_vmodel_iss.o

# Ф1: the SoC RTL (ft2_tb = ft2_soc + ft2_video) on the pin models of the SDRAM / SRAM: obj_rtl/tb_rtl
CORE ?= VexRiscv_16k2wd
MODS := ../../modules/rtl
RTL := ft2_tb.v ../rtl/ft2_soc.v ../rtl/spi_master.v ../rtl/ft2_sdram.v ../rtl/ft2_sram.v ../rtl/ft2_video.v ../rtl/vexriscv/$(CORE).v \
       $(MODS)/ctl/kg_sync.v
obj_rtl/tb_rtl: tb_rtl.cpp sdcard.h $(RTL)
	verilator --cc --exe --build -j 3 -O3 -Wno-fatal -Wno-lint -Wno-style -Wno-MULTIDRIVEN \
	  --top-module ft2_tb -Mdir obj_rtl -o tb_rtl \
	  -CFLAGS "-O2" -MAKEFLAGS "OPT_FAST=-O3 OPT_SLOW=-O1" $(RTL) tb_rtl.cpp >obj_rtl.log 2>&1 || { tail -20 obj_rtl.log; exit 1; }

# test_sdwrite.sh: files into / out of an exFAT image (the firmware's FatFs on the host)
fatimg: fatimg.c ../fw/fatfs/ff.c ../fw/fatfs/ffunicode.c ../fw/fatfs/ffconf.h
	$(CC) -O2 -I../fw/fatfs -o $@ fatimg.c ../fw/fatfs/ff.c ../fw/fatfs/ffunicode.c
