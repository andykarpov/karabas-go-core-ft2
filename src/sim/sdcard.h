// Ф1 model of an SD card in SPI mode for the ISS (byte level) and tb_rtl (bit level at the pins): the SD2 slot
// of the core (src/rtl/spi_master.v, src/fw/sd.c). An image file in memory (--sd img: a FAT volume, mkfs.vfat;
// writes stay in memory, the file is never changed). SDHC: block addresses, OCR CCS = 1.
// Commands: CMD0, CMD8, CMD55 + ACMD41 (idle once, then ready), CMD58, CMD16, CMD17, CMD18 + CMD12, CMD24.
// CRC not checked. A response comes one byte after the command (NCR 1), a data token one byte after R1.
// Byte level: xfer(in) returns the byte the card drives while `in` comes (decided before it), then takes `in`.
#pragma once
#include <cstdint>
#include <cstdio>
#include <deque>
#include <vector>

struct SdCard {
    std::vector<uint8_t> img;
    bool present = false, cs = false;       // cs: selected (CS_N low)
    std::deque<uint8_t> out;               // the bytes the card sends next (0xFF when empty)
    uint8_t cmd[6]; int ncmd = 0;
    bool app = false, ready = false;
    int acmd41 = 0;
    bool multi = false; uint32_t mlba = 0;  // CMD18 streaming
    int wstate = 0; uint32_t wlba = 0; int wn = 0; uint8_t wbuf[514];   // CMD24: 1 token wait, 2 data
    uint64_t reads = 0, writes = 0, cmds = 0;

    bool load(const char *path) {
        FILE *f = fopen(path, "rb");
        if (!f) { perror(path); return false; }
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        img.assign((size_t)n, 0);
        if (fread(img.data(), 1, (size_t)n, f) != (size_t)n) { fclose(f); return false; }
        fclose(f);
        present = true;
        return true;
    }
    uint32_t sectors() const { return (uint32_t)(img.size() / 512); }
    void block(uint32_t lba) {
        out.push_back(0xFF); out.push_back(0xFE);
        for (int i = 0; i < 512; i++) out.push_back(lba < sectors() ? img[(size_t)lba * 512 + i] : 0);
        out.push_back(0xFF); out.push_back(0xFF);
        reads++;
    }
    void r1(uint8_t v) { out.push_back(0xFF); out.push_back(v); }
    void select(bool on) {
        if (on == cs) return;
        cs = on;
        if (!on) { out.clear(); ncmd = 0; multi = false; wstate = 0; }
    }
    void command() {
        uint8_t c = cmd[0] & 0x3f;
        uint32_t arg = (uint32_t)cmd[1] << 24 | cmd[2] << 16 | cmd[3] << 8 | cmd[4];
        bool a = app; app = false;
        cmds++;
        out.clear();
        uint8_t idle = ready ? 0x00 : 0x01;
        if (a && c == 41) { if (++acmd41 >= 2) ready = true; r1(ready ? 0x00 : 0x01); return; }
        switch (c) {
        case 0: ready = false; acmd41 = 0; multi = false; r1(0x01); break;
        case 8: r1(idle); out.push_back(0); out.push_back(0); out.push_back(0x01); out.push_back(cmd[4]); break;
        case 55: app = true; r1(idle); break;
        case 58: r1(idle); out.push_back(0xC0); out.push_back(0xFF); out.push_back(0x80); out.push_back(0x00); break;
        case 16: r1(idle); break;
        case 17: r1(0x00); block(arg); break;
        case 18: r1(0x00); multi = true; mlba = arg; block(mlba++); break;
        case 12: multi = false; out.push_back(0xFF); out.push_back(0x00); break;
        case 24: r1(0x00); wstate = 1; wlba = arg; break;
        default: r1(0x04); break;            // illegal command
        }
    }
    // the byte the card drives next (taken at the start of a byte, before the host's byte is known)
    uint8_t next_out() {
        if (!present || !cs) return 0xFF;
        if (out.empty() && multi) block(mlba++);
        if (out.empty()) return 0xFF;
        uint8_t o = out.front(); out.pop_front();
        return o;
    }
    // the byte the host sent
    void take(uint8_t in) {
        if (!present || !cs) return;
        if (wstate == 1) {
            if (in == 0xFE) { wstate = 2; wn = 0; }
        } else if (wstate == 2) {
            wbuf[wn++] = in;
            if (wn == 514) {
                if (wlba < sectors()) for (int i = 0; i < 512; i++) img[(size_t)wlba * 512 + i] = wbuf[i];
                writes++;
                wstate = 0;
                out.clear(); out.push_back(0x05); out.push_back(0x00); out.push_back(0x00);  // accepted, busy, free
            }
        } else if (ncmd > 0 || (in & 0xC0) == 0x40) {
            cmd[ncmd++] = in;
            if (ncmd == 6) { ncmd = 0; command(); }
        }
    }
    uint8_t xfer(uint8_t in) { uint8_t o = next_out(); take(in); return o; }
};

// tb_rtl: the pins, SPI mode 0 (MISO valid before a rising SCK, the next bit after a falling one). step() once
// per clock with the pins of the SoC; miso = the pin to drive.
struct SdPins {
    SdCard *sd = nullptr;
    int bit = 0, miso = 1;
    uint8_t rx = 0, cur = 0xFF;
    bool have = false, sck0 = false;
    void step(bool cs_n, bool sck, bool mosi) {
        sd->select(!cs_n);
        if (cs_n) { bit = 0; have = false; miso = 1; sck0 = sck; return; }
        if (!have) { cur = sd->next_out(); have = true; bit = 0; miso = cur >> 7; }
        if (!sck0 && sck) {                                  // rising: the host's bit
            rx = (uint8_t)(rx << 1 | (mosi ? 1 : 0));
            if (++bit == 8) { sd->take(rx); have = false; }
        } else if (sck0 && !sck && have && bit > 0)          // falling: the card's next bit
            miso = (cur >> (7 - bit)) & 1;
        if (!have) { cur = sd->next_out(); have = true; bit = 0; miso = cur >> 7; }
        sck0 = sck;
    }
};
