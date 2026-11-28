/*
C interface to the ChatterGram modem and audio for the Flutter app (dart:ffi)

One engine per process. cg_start() opens the default microphone and runs
audio and decoding on a worker thread; the app polls cg_poll() for decoded
messages and status, and cg_spectrum() for the waterfall. All functions may
be called from the Dart main isolate; none of them block on audio.
*/

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#define CG_EXPORT __declspec(dllexport)
#else
#define CG_EXPORT __attribute__((visibility("default")))
#endif

enum {
	// Decoder events, same order as chattergram::Event::Type.
	CG_SYNC = 0,
	CG_RECEIVED = 1,
	CG_DECODE_FAILED = 2,
	CG_PING = 3,
	CG_UNSUPPORTED = 4,
	CG_PREAMBLE_FAIL = 5,
	CG_HEAP_ERROR = 6,
	// Engine status.
	CG_TX_STARTED = 100,
	CG_TX_ENDED = 101,   // after every cg_transmit(), also when it failed
	CG_LISTENING = 102,
	CG_NOTICE = 103,     // text in payload
	CG_ERROR = 104,      // text in payload
};

enum { CG_PAYLOAD_MAX = 170, CG_CALL_MAX = 9 };
enum { CG_SPECTROGRAM_WIDTH = 360, CG_SPECTROGRAM_HEIGHT = 128 };

typedef struct {
	int32_t type;
	int32_t mode;
	int32_t flipped_bits;
	int32_t payload_len;
	float cfo;
	char call_sign[16];   // NUL terminated
	char payload[256];    // payload_len bytes, NUL terminated
} cg_event;

// Starts the engine at the given sample rate (48000 is a good default),
// replacing one that is still running. Returns 0, or -1 if the rate is
// unsupported.
// Audio errors arrive later as CG_ERROR events.
CG_EXPORT int32_t cg_start(int32_t rate);

CG_EXPORT void cg_stop(void);

// Queues one transmission; len 0 sends a ping. Returns 0, or -1 if the
// call sign is invalid, the payload is longer than CG_PAYLOAD_MAX or the
// engine is not running. Each accepted call ends with CG_TX_ENDED.
CG_EXPORT int32_t cg_transmit(const uint8_t *payload, int32_t len, const char *call_sign,
	int32_t carrier_frequency, int32_t noise_symbols, int32_t fancy_header);

// Stops the current transmission.
CG_EXPORT void cg_abort(void);

// Returns 1 and fills `out` if an event is waiting, otherwise 0.
CG_EXPORT int32_t cg_poll(cg_event *out);

// Copies the waterfall (CG_SPECTROGRAM_WIDTH x CG_SPECTROGRAM_HEIGHT pixels,
// 0xAARRGGBB) if it changed since *serial; returns 1 then and updates *serial.
CG_EXPORT int32_t cg_spectrogram(uint32_t *pixels, uint64_t *serial);

// Splits UTF-8 text into transmissions as the desktop app does. Writes up to
// `max` (start, length) byte ranges and returns how many there are.
CG_EXPORT int32_t cg_split(const uint8_t *text, int32_t len, int32_t *starts, int32_t *lengths, int32_t max);

// FRS and GMRS channels (US), from core/band_plans.
enum { CG_SERVICE_FRS = 0, CG_SERVICE_GMRS = 1 };

typedef struct {
	char name[8];     // "1".."22", "15R".."22R"
	double mhz;       // receive frequency, and transmit on simplex channels
	double tx_mhz;    // transmit frequency (differs on repeater channels)
	double max_watts; // power limit
} cg_channel;

// Copies up to `max` channels of the service into `out` and returns how
// many the service has.
CG_EXPORT int32_t cg_channels(int32_t service, cg_channel *out, int32_t max);

// 1 if the call sign can be transmitted.
CG_EXPORT int32_t cg_valid_call(const char *call_sign);

// 1 if the Maidenhead locator is valid (2, 4, 6 or 8 characters).
CG_EXPORT int32_t cg_valid_grid(const char *grid);

#ifdef __cplusplus
}
#endif
