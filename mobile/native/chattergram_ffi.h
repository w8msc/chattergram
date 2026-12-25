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
#elif defined(__APPLE__)
// "used" also keeps the linker from dead-stripping the functions when the
// library is linked statically into the iOS app, where nothing but Dart's
// dlsym() refers to them.
#define CG_EXPORT __attribute__((visibility("default"), used))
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
	CG_AUDIO_SAVED = 7,  // a reception was recorded; its path in payload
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
	// Why a reception did (not) decode (core/rx_diagnostics), for
	// CG_RECEIVED, CG_DECODE_FAILED and CG_PREAMBLE_FAIL: one line of
	// measurements, and the likely causes one per line. NUL terminated,
	// empty when there is nothing to say.
	char summary[256];
	char hints[1024];
	int32_t failed;       // CG_AUDIO_SAVED: 1 if the reception failed
} cg_event;

// Starts the engine at the given sample rate (48000 is a good default),
// replacing one that is still running. Returns 0, or -1 if the rate is
// unsupported.
// Audio errors arrive later as CG_ERROR events.
CG_EXPORT int32_t cg_start(int32_t rate);
// Like cg_start(), with the audio devices to use; empty or NULL is the
// system's choice. On Android a device is "aaudio:<AudioDeviceInfo id>". A
// device that is not connected is an error (CG_ERROR), never replaced by
// another one.
CG_EXPORT int32_t cg_start_devices(int32_t rate, const char *input_device, const char *output_device);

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

// The input level of the last 100 ms in dBFS (-120 while muted after a
// transmission). Returns 1 if the input clipped in the last second, 0 if
// not, -1 if the engine is not running.
CG_EXPORT int32_t cg_input_level(float *peak_dbfs, float *rms_dbfs);

// Records receptions to WAV files in `dir`, each announced by
// CG_AUDIO_SAVED: mode CG_RECORD_FAILED or CG_RECORD_ALL. The oldest are
// deleted beyond max_files recordings or max_megabytes. An empty or NULL
// dir, or CG_RECORD_OFF, turns it off. Kept for engines started later.
enum { CG_RECORD_OFF = 0, CG_RECORD_FAILED = 1, CG_RECORD_ALL = 2 };
CG_EXPORT void cg_set_recording(const char *dir, int32_t mode, int32_t max_files, int32_t max_megabytes);

// Copies the waterfall (CG_SPECTROGRAM_WIDTH x CG_SPECTROGRAM_HEIGHT pixels,
// 0xAARRGGBB) if it changed since *serial; returns 1 then and updates *serial.
CG_EXPORT int32_t cg_spectrogram(uint32_t *pixels, uint64_t *serial);

// Splits UTF-8 text into transmissions as the desktop app does. Writes up to
// `max` (start, length) byte ranges and returns how many there are.
CG_EXPORT int32_t cg_split(const uint8_t *text, int32_t len, int32_t *starts, int32_t *lengths, int32_t max);

// Appends one QSO to an ADIF log (.adif) with the desktop app's writer
// (core/adif), creating the file with a header if needed. Times are UTC
// seconds since 1970; time_off 0 = not written. Empty strings and
// freq_mhz 0 leave fields out. Returns 0, or -1 with a message in `error`.
CG_EXPORT int32_t cg_adif_append(const char *path, const char *call, const char *station_callsign,
	int64_t time_on, int64_t time_off, const char *band, double freq_mhz, const char *my_gridsquare,
	const char *gridsquare, const char *rst_sent, const char *rst_rcvd, const char *comment,
	const char *program_version, char *error, int32_t error_size);

// Ham band plan presets (core/band_plans): 0 = US (ARRL), 1 = IARU Region 1.
enum { CG_PLAN_US = 0, CG_PLAN_IARU_R1 = 1 };

typedef struct {
	char band[8];  // ADIF band, e.g. "2m"
	double mhz;    // FM channel or USB dial frequency
	int32_t usb;   // 0 = FM, 1 = USB
} cg_preset;

// Copies up to `max` presets of the plan into `out`, bands lowest first and
// FM before USB within a band, and returns how many there are.
CG_EXPORT int32_t cg_band_presets(int32_t plan, cg_preset *out, int32_t max);

// The ADIF VHF/UHF band names, lowest first, separated by spaces, e.g.
// "6m 4m 2m ...". Returns the length written (without the NUL).
CG_EXPORT int32_t cg_adif_bands(char *out, int32_t size);

// The ADIF band of a frequency, e.g. "2m" for 145.5; empty if outside.
CG_EXPORT int32_t cg_adif_band(double mhz, char *out, int32_t size);

// The operator's responsibility notice (core/operator_notice), shown at
// first start. Parts: 0 title, 1 intro, 2 points (one per line), 3 closing.
// Copies the part into `out` and returns its length (without the NUL).
CG_EXPORT int32_t cg_operator_notice(int32_t part, char *out, int32_t size);

// The notice's version; raised when its wording changes.
CG_EXPORT int32_t cg_operator_notice_version(void);

// 1 if the call sign can be transmitted, also with a slash (W8MSC/P,
// VE3/W8MSC); see validate_call_sign() in core/modem.hh.
CG_EXPORT int32_t cg_valid_call(const char *call_sign);

// The call that goes into the transmission header: the base call of one
// with a slash (W8MSC for W8MSC/P); see header_call_sign() in
// core/modem.hh. Writes it to out (NUL-terminated) and returns its length,
// 0 if the call is invalid.
CG_EXPORT int32_t cg_header_call(const char *call_sign, char *out, int32_t size);

// 1 if both calls name the same station as a header shows it (W8MSC,
// W8MSC/P, VE3/W8MSC); see same_station() in core/modem.hh.
CG_EXPORT int32_t cg_same_station(const char *a, const char *b);

// The NMEA 0183 GGA sentence for a position (<GPS> macro), see
// format_gga() in core/nmea.hh. Latitude and longitude in degrees (north
// and east positive); has_altitude 0 leaves altitude out; satellites < 0
// and hdop < 0 are unknown; utc_ms is the time of the fix. Writes it to out
// (NUL-terminated) and returns its length.
CG_EXPORT int32_t cg_format_gga(double latitude, double longitude, int32_t has_altitude, double altitude_m,
	int32_t satellites, double hdop, int64_t utc_ms, char *out, int32_t size);

// 1 if the Maidenhead locator is valid (2, 4, 6 or 8 characters).
CG_EXPORT int32_t cg_valid_grid(const char *grid);

// The grid square a message reports ("..., grid EN82"), as UTF-8 text; see
// grid_in_message() in core/adif.hh. Writes it to out (NUL-terminated) and
// returns its length, 0 if there is none.
CG_EXPORT int32_t cg_grid_in_message(const char *text, char *out, int32_t size);

// 1 if the UTF-8 text names call_sign as a whole word, also as W8MSC/P or
// VE3/W8MSC; see message_names_call() in core/call_alert.hh.
CG_EXPORT int32_t cg_names_call(const char *text, const char *call_sign);

// Plays the call-sign ding (core/call_alert) on `device`, named as for
// cg_start_devices(), on its own audio stream beside the modem's. Returns
// 0, or -1 if the device could not be opened. cg_call_alert_stop() closes
// the stream once the ding (0.6 s) has played.
CG_EXPORT int32_t cg_call_alert(const char *device);
CG_EXPORT void cg_call_alert_stop(void);

// 1 if the UTF-8 text is a general call starting with the word CQ; see
// is_cq_call() in core/adif.hh.
CG_EXPORT int32_t cg_is_cq_call(const char *text);

// The sample station and conversation for screenshots (core/demo), the
// same as the desktop's --demo. Parts: 0 my call, 1 my grid, 2 band,
// 3 frequency in MHz, 4 other call, 5 other grid, 6 draft, 7 messages: one
// per line, oldest first, as kind (R, S or I), call, info, text and seconds
// ago separated by tabs. Copies the part into `out` and returns its length
// (without the NUL).
CG_EXPORT int32_t cg_demo(int32_t part, char *out, int32_t size);

#ifdef __cplusplus
}
#endif
