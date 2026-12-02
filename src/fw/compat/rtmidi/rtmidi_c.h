/* karabas: the part of the rtmidi C API that ft2_midi.c uses (upstream rtmidi is not built). One input port,
   "USB MIDI": the USB MIDI keyboard of the board (the firmware's CMD_MIDI -> kg_mcu2 PORT 2 -> MIDI_IN of
   ft2_soc). The callback is called from the main loop by kg_midi_poll (src/fw/kg_midi.c), not from a thread. */
#pragma once
#include <stdbool.h>
#include <stddef.h>

struct RtMidiWrapper {
	void *ptr;
	void *callback_proxy;
	void *error_callback_proxy;
	bool ok;
	char *msg;
};
typedef struct RtMidiWrapper *RtMidiPtr;
typedef struct RtMidiWrapper *RtMidiInPtr;
typedef void (*RtMidiCCallback)(double timeStamp, const unsigned char *message, size_t messageSize, void *userData);

void rtmidi_open_port(RtMidiPtr device, unsigned int portNumber, const char *portName);
void rtmidi_close_port(RtMidiPtr device);
unsigned int rtmidi_get_port_count(RtMidiPtr device);
int rtmidi_get_port_name(RtMidiPtr device, unsigned int portNumber, char *bufOut, int *bufLen);
RtMidiInPtr rtmidi_in_create_default(void);
void rtmidi_in_free(RtMidiInPtr device);
void rtmidi_in_set_callback(RtMidiInPtr device, RtMidiCCallback callback, void *userData);
void rtmidi_in_cancel_callback(RtMidiInPtr device);
void rtmidi_in_ignore_types(RtMidiInPtr device, bool midiSysex, bool midiTime, bool midiSense);
