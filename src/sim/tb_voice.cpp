// Ф3: the RTL voice engine (src/rtl/ft2_voice.v) against the C model (src/fw/kg_vmodel.c), sample by sample, on an
// ISS trace (--vtrace) + SDRAM snapshot (--vmem). Each sample clock of the trace: its writes go to both (the RTL
// held between samples), the model makes its sample if running, the RTL makes one (hold released for one sample)
// and both must be equal. The SDRAM answers a burst after a random 3..24 clocks with random gaps between the words
// (seed). The RTL runs as fast as it can (the FIFO drained every clock): the clocks of a sample are its cost.
// usage: tb_voice trace.bin sdram.bin [seed] [max_samples]
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <vector>
#include "Vft2_voice.h"
#include "verilated.h"
#define KG_VMODEL_ISS
extern "C" {
#include "../fw/kg_vmix.h"
const uint8_t *kg_vmodel_mem(uint32_t addr);
}

static std::vector<uint8_t> sdram(32u << 20);
static const uint8_t zero8[2] = { 0, 0 };
extern "C" const uint8_t *kg_vmodel_mem(uint32_t a) { a -= 0x10000000u; return a < (32u << 20) ? &sdram[a] : zero8; }

static Vft2_voice *t;
static uint64_t clocks;
static uint32_t rng = 1, lat = 0;
static uint32_t rnd(uint32_t n) { rng = rng * 1103515245u + 12345u; return (rng >> 8) % n; }

static void tick()
{
    // the SDRAM: an ack with the word at m_adr after the latency
    t->m_ack = 0;
    if (t->m_cyc) {
        if (lat) lat--;
        else {
            uint32_t a = (uint32_t)t->m_adr << 2, w;
            memcpy(&w, &sdram[a & ((32u << 20) - 1)], 4);
            t->m_ack = 1; t->m_dat = w;
            lat = rnd(4) == 0 ? rnd(3) : 0;
        }
    } else lat = 3 + rnd(22);
    t->clk = 0; t->eval();
    t->clk = 1; t->eval();
    clocks++;
}

static void cpu_write(uint32_t ofs, uint32_t v)
{
    t->cpu_we = 1; t->cpu_adr = ofs >> 2; t->cpu_dat = v;
    tick();
    t->cpu_we = 0;
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s trace.bin sdram.bin [seed] [max_samples]\n", argv[0]); return 2; }
    FILE *ft = fopen(argv[1], "rb"), *fm = fopen(argv[2], "rb");
    if (!ft || !fm) { perror("open"); return 2; }
    if (fread(sdram.data(), 1, sdram.size(), fm) != sdram.size()) { fprintf(stderr, "short snapshot\n"); return 2; }
    fclose(fm);
    rng = argc > 3 ? (uint32_t)atoi(argv[3]) : 1;
    const uint64_t max_smp = argc > 4 ? strtoull(argv[4], 0, 10) : ~0ull;
    kg_vmodel_config(5);

    t = new Vft2_voice;
    t->reset = 1; tick(); tick(); t->reset = 0;
    t->hold = 1; t->smp_stb = 1;

    uint32_t w[3], k = 0;
    uint64_t made = 0, bad = 0, cyc_max = 0, cyc_sum = 0;
    bool more = fread(w, 4, 3, ft) == 3;
    while (more && made < max_smp) {
        // the writes before sample clock k
        while (more && w[0] == k && w[1] != 0xffffffffu) {
            kg_vmodel_write(w[1], w[2]);
            cpu_write(w[1], w[2]);
            more = fread(w, 4, 3, ft) == 3;
        }
        if (!more || (w[1] == 0xffffffffu && k >= w[0])) break;   // the end record: the clocks run out
        const bool ran = (kg_vmodel_read(KG_VSTAT_OFS) & 4) != 0;
        kg_vmodel_strobe();
        k++;
        if (!ran) continue;
        int16_t el, er;
        kg_vmodel_out(&el, &er);
        // the RTL: one sample
        t->hold = 0;
        uint64_t c0 = clocks, guard = 0;
        while (!t->busy) { tick(); if (++guard > 100) { fprintf(stderr, "RTL does not start at sample %llu\n", (unsigned long long)made); return 1; } }
        t->hold = 1;
        while (!t->o_vld) { tick(); if (++guard > 200000) { fprintf(stderr, "RTL hangs at sample %llu\n", (unsigned long long)made); return 1; } }
        const uint64_t c = clocks - c0;
        cyc_sum += c; if (c > cyc_max) cyc_max = c;
        const int16_t rl = (int16_t)t->o_l, rr = (int16_t)t->o_r;
        if (rl != el || rr != er) {
            if (bad < 10) fprintf(stderr, "sample %llu (clock %u): RTL %d %d model %d %d\n", (unsigned long long)made, k - 1, rl, rr, el, er);
            bad++;
        }
        made++;
        tick();
    }
    printf("tb_voice: %llu samples, %llu differ; clocks a sample avg %.0f max %llu (48 kHz at 75 MHz: 1562); RTL clocks %llu\n",
           (unsigned long long)made, (unsigned long long)bad, made ? (double)cyc_sum / made : 0.0,
           (unsigned long long)cyc_max, (unsigned long long)clocks);
    kg_vmodel_report();
    delete t;
    return bad ? 1 : 0;
}
