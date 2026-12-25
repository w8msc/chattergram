/*
Persistent application settings
*/

#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

#include "band_plans.hh"
#include "modem.hh"
#include "ptt.hh"

class QLineEdit;

namespace chattergram {

struct AudioSettings {
	QString device;            // empty = system default
	int rate = 48000;
	Channel channel = Channel::Mono;

	bool operator==(const AudioSettings &o) const {
		return device == o.device && rate == o.rate && channel == o.channel;
	}

	bool operator!=(const AudioSettings &o) const {
		return !(*this == o);
	}
};

// How the app keys the radio. With None the radio's VOX has to do it.
struct PttSettings {
	PttMethod method = PttMethod::None;
	QString port;               // serial port or HID device id; empty CM108 = first found
	int gpio = kCm108DefaultGpio;
	int lead_ms = 200;          // keyed before the audio starts
	int tail_ms = 100;          // keyed after the audio ends

	bool operator==(const PttSettings &o) const {
		return method == o.method && port == o.port && gpio == o.gpio && lead_ms == o.lead_ms && tail_ms == o.tail_ms;
	}

	bool operator!=(const PttSettings &o) const {
		return !(*this == o);
	}
};

constexpr int kPttMaxDelayMs = 2000;

// Where <GPS> gets the position: a GPS receiver on this serial/USB port,
// or with no port the computer's own location (Qt Positioning: macOS
// Location Services, GeoClue on Linux).
struct GpsSettings {
	QString port;               // empty = the computer's location
	int baud = 9600;            // kGpsDefaultBaud

	bool operator==(const GpsSettings &o) const {
		return port == o.port && baud == o.baud;
	}

	bool operator!=(const GpsSettings &o) const {
		return !(*this == o);
	}
};

// Range of the recording limits in Settings → Debugging.
constexpr int kMinRecordings = 1, kMaxRecordings = 10000;
constexpr int kMinRecordingMb = 1, kMaxRecordingMb = 10000;

// Call signs are always upper case: converts what is typed or pasted into
// `edit` as it happens, keeping the cursor where it was.
void force_upper_case(QLineEdit *edit);

// A grid square good enough to transmit with: 4, 6 or 8 characters.
bool valid_station_grid(const QString &grid);

enum class Appearance { System, Light, Dark };

struct Settings {
	QString call_sign;          // required to transmit, see station_complete()
	Appearance appearance = Appearance::System;

	AudioSettings output;
	AudioSettings input;
	int carrier_frequency = 1500;
	bool ultrasonic = false;
	int noise_symbols = 6;
	bool fancy_header = false;
	// Hold off idle system sleep while the app is open (keep_awake.hh).
	bool keep_awake = true;
	// Ding when a received message names our call sign (core/call_alert).
	// It plays on alert_device, never on the radio's output.
	bool call_alert = true;
	QString alert_device;       // empty = system default
	// Debugging mode: explain each reception (signal quality, level,
	// likely causes; core/rx_diagnostics) and record receptions to
	// recordings_dir() as `recording` says, within the limits.
	bool debug_mode = false;
	Recording recording = Recording::Failed;
	RecordingLimits recording_limits;

	// Documents/ChatterGram/Recordings.
	static QString recordings_dir();

	// True if the ding would go to the device that feeds the radio, so it
	// must not play: the same named device, or both the system default.
	bool alert_goes_to_radio() const {
		return alert_device == output.device;
	}

	PttSettings ptt;
	GpsSettings gps;

	// ADIF log. "Log QSO" always writes to it; per-message records are an
	// option because they would duplicate logged QSOs.
	bool adif_log_messages = false;
	QString adif_path;          // empty = default_adif_path()
	bool adif_log_sent = true;  // with adif_log_messages: also log what we send
	BandPlan band_plan = BandPlan::US;
	QString band;               // ADIF band from the main window, empty = not set
	double radio_freq_mhz = 0;  // dial frequency for FREQ/BAND, 0 = unknown
	QString my_grid;            // Maidenhead locator for MY_GRIDSQUARE; optional, 4+ characters if set

	// Plain text log of every message sent and received.
	QString message_log_path;   // empty = default_message_log_path()

	QString adifPath() const;

	static QString default_adif_path();

	// chattergram-messages.txt in the ADIF log's folder.
	QString default_message_log_path() const;

	QString messageLogPath() const;

	// Transmitting stays locked until the station's call sign and grid
	// square (at least 4 characters, e.g. FN31) are set.
	bool station_complete() const;

	// What is still missing for station_complete(), e.g. {"call sign"}.
	QStringList station_missing() const;

	EncoderSettings encoder() const {
		EncoderSettings e;
		e.carrier_frequency = carrier_frequency;
		e.noise_symbols = noise_symbols;
		e.fancy_header = fancy_header;
		return e;
	}

	// Allowed carrier range for the current output configuration; same
	// rules as the Android app.
	int max_carrier() const;

	int min_carrier() const;

	// Clamp everything into valid ranges (also used after loading).
	void sanitize();

	static Settings load();

	void save() const;
};

struct LogEntry {
	enum class Kind { Received, Sent, Info };
	QDateTime time;
	Kind kind = Kind::Info;
	QString call;
	QString info;  // "Received", "Transmitted", "Received a ping from W1AW", ...
	QString text;  // message body, empty for info lines
	// Sent text that was split: this is part number `part` of `parts`.
	int part = 1, parts = 1;
};

// One message log line, UTF-8, time in UTC. Continuation lines of a
// multi-line message are indented so each entry starts at column 0.
QString message_log_line(const LogEntry &e);

// Appends to the message log, creating the file and its folder as needed.
bool append_message_log(const QString &path, const LogEntry &e, QString &err);

// The receive pane holds this session only; this deletes history that
// earlier builds saved between runs.
void forget_saved_log();

constexpr int kMaxLogEntries = 500;

// The operator notice version the user accepted (core/operator_notice),
// 0 if none. Kept apart from Settings so saving settings can't reset it.
int accepted_notice_version();
void set_accepted_notice_version(int version);

}
