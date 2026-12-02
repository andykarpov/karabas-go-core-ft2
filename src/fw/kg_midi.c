/* MIDI input of ft2-clone (HAS_MIDI): the rtmidi C API that ft2_midi.c uses (compat/rtmidi/rtmidi_c.h) with one
   port, "USB MIDI" = the USB MIDI keyboard of the board: the firmware (CMD_MIDI) -> kg_mcu2 PORT 2 -> the byte
   FIFO of ft2_soc (MIDI_IN register). kg_midi_poll (each frame, the main loop) takes the bytes, makes the messages
   (status + data; the firmware sends no running status, it is accepted anyway; system bytes dropped) and calls the
   callback of ft2_midi.c: note on / off, the modulation wheel, pitch bend, as rtmidi's thread would. The bench
   scenario puts bytes in with kg_midi_inject (the command "midi"). */
#include <stdint.h>
#include <string.h>
#include "rtmidi/rtmidi_c.h"
#include "kg_plat.h"

static struct RtMidiWrapper dev;
static RtMidiCCallback cb;
static void *cb_data;
static int created, opened;
static const char port_name[] = "USB MIDI";

RtMidiInPtr rtmidi_in_create_default(void) { dev.ok = true; created = 1; return &dev; }
void rtmidi_in_free(RtMidiInPtr d) { (void)d; created = 0; cb = 0; opened = 0; }
unsigned int rtmidi_get_port_count(RtMidiPtr d) { (void)d; return 1; }
int rtmidi_get_port_name(RtMidiPtr d, unsigned int n, char *buf, int *len)
{
    (void)n;
    d->ok = true;
    if (!buf) { *len = (int)sizeof port_name; return *len; }
    int m = *len < (int)sizeof port_name ? *len : (int)sizeof port_name;
    if (m > 0) { memcpy(buf, port_name, (size_t)m); buf[m - 1] = 0; }
    return m;
}
void rtmidi_open_port(RtMidiPtr d, unsigned int n, const char *name) { (void)name; d->ok = n == 0; opened = n == 0; }
void rtmidi_close_port(RtMidiPtr d) { (void)d; opened = 0; }
void rtmidi_in_set_callback(RtMidiInPtr d, RtMidiCCallback c, void *u) { d->ok = true; cb = c; cb_data = u; }
void rtmidi_in_cancel_callback(RtMidiInPtr d) { (void)d; cb = 0; }
void rtmidi_in_ignore_types(RtMidiInPtr d, bool s, bool t, bool a) { (void)d; (void)s; (void)t; (void)a; }

/* the bench: bytes put in by the scenario, taken before the hardware's */
static uint8_t inj[256];
static uint8_t inj_r, inj_w;
void kg_midi_inject(uint8_t b)
{
    if ((uint8_t)(inj_w + 1) != inj_r) inj[inj_w++] = b;
}

static int next_byte(void)
{
    if (inj_r != inj_w) return inj[inj_r++];
    return kg_midi_in();
}

static uint8_t msg[3], status;
static int have, need;

static void byte_in(uint8_t b)
{
    if (b >= 0xF8) return;                       /* real time: between the bytes of a message, dropped */
    if (b >= 0xF0) { status = 0; have = 0; return; }   /* system common / SysEx: not ours, it ends running status */
    if (b & 0x80)
    {
        status = b; have = 0;
        need = (b & 0xF0) == 0xC0 || (b & 0xF0) == 0xD0 ? 1 : 2;
        return;
    }
    if (!status) return;                         /* data without a status */
    msg[1 + have++] = b;
    if (have < need) return;
    msg[0] = status;
    have = 0;                                    /* running status: the next data bytes make another message */
    if (cb && opened) cb(0.0, msg, (size_t)(1 + need), cb_data);
}

void kg_midi_poll(void)
{
    for (int n = 0; n < 256; n++)                /* at most a FIFO's worth a frame */
    {
        const int b = next_byte();
        if (b < 0) break;
        byte_in((uint8_t)b);
    }
}
