/* Ф3: the voice engine model (src/fw/kg_vmodel.c) replayed from an ISS trace (--vtrace) and the SDRAM snapshot
   (--vmem): the writes go in before the sample clock they were made before, as in the ISS. The WAV must equal the
   ISS --wav byte for byte: then the trace + snapshot are a complete input for the RTL bench (tb_voice).
   usage: vreplay trace.bin sdram.bin out.wav */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#define KG_VMODEL_ISS
#include "../fw/kg_vmix.h"

static uint8_t *sdram;
static const uint8_t zero8[2];
const uint8_t *kg_vmodel_mem(uint32_t a)
{
    a -= 0x10000000u;
    return a < (32u << 20) ? &sdram[a] : zero8;
}

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage: %s trace.bin sdram.bin out.wav\n", argv[0]); return 2; }
    FILE *t = fopen(argv[1], "rb"), *m = fopen(argv[2], "rb");
    if (!t || !m) { perror("open"); return 2; }
    sdram = calloc(32u << 20, 1);
    if (fread(sdram, 1, 32u << 20, m) != (32u << 20)) { fprintf(stderr, "short snapshot\n"); return 2; }
    fclose(m);
    kg_vmodel_config(5);
    kg_vmodel_wav(argv[3]);
    uint32_t w[3], n = 0;
    while (fread(w, 4, 3, t) == 3)
    {
        while (n < w[0]) { kg_vmodel_strobe(); n++; }
        if (w[1] == 0xffffffffu) break;
        kg_vmodel_write(w[1], w[2]);
    }
    fclose(t);
    kg_vmodel_report();
    return 0;
}
