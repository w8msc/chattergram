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
class QSettings;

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

// Call signs are always upper case: converts what is typed or pasted into
// `edit` as it happens, keeping the cursor where it was.
void force_upper_case(QLineEdit *edit);

// A grid square good enough to transmit with: 4, 6 or 8 characters.
bool valid_station_grid(const QString &grid);

enum class Appearance { System, Light, Dark };

// Which radio service the station transmits on. It decides what must be set
// before transmitting and whether QSO logging (ADIF, bands) is offered:
//   Ham   call sign and grid square required; QSO logging
//   GMRS  call sign required
//   FRS   nothing required; without a call sign the header says ANONYMOUS
enum class RadioService { Ham, GMRS, FRS };

// Sent in the header by FRS stations without a call sign, as Rattlegram does.
inline const QString kAnonymousCall = QStringLiteral("ANONYMOUS");

QString radio_service_name(RadioService service);

// FRS and GMRS channels for the service; empty for ham, which uses bands.
const std::vector<RadioChannel> &radio_channels(RadioService service);

struct Settings {
	RadioService service = RadioService::Ham;
	// The station's call sign for each service, since the licences differ
	// (a ham call, a GMRS call). Empty = none; FRS then sends ANONYMOUS.
	QString ham_call_sign, gmrs_call_sign, frs_call_sign;
	Appearance appearance = Appearance::System;

	AudioSettings output;
	AudioSettings input;
	int carrier_frequency = 1500;
	bool ultrasonic = false;
	int noise_symbols = 6;
	bool fancy_header = false;

	PttSettings ptt;

	bool repeater = false;
	int repeater_delay = 1;     // seconds
	int repeater_debounce = 60; // seconds, 0 = allow bouncing

	// ADIF log. "Log QSO" always writes to it; per-message records are an
	// option because they would duplicate logged QSOs.
	bool adif_log_messages = false;
	QString adif_path;          // empty = default_adif_path()
	bool adif_log_sent = true;  // with adif_log_messages: also log what we send
	BandPlan band_plan = BandPlan::US;
	QString band;               // ADIF band from the main window, empty = not set
	// FRS and GMRS channel from the main window, kept per service, e.g. "15R";
	// empty = not set.
	QString gmrs_channel, frs_channel;
	double radio_freq_mhz = 0;  // dial frequency for FREQ/BAND, 0 = unknown
	QString my_grid;            // ham only: Maidenhead locator for MY_GRIDSQUARE, required to transmit

	// Plain text log of every message sent and received.
	QString message_log_path;   // empty = default_message_log_path()

	QString adifPath() const;

	static QString default_adif_path();

	// chattergram-messages.txt in the ADIF log's folder.
	QString default_message_log_path() const;

	QString messageLogPath() const;

	// Transmitting stays locked until what the service requires is set: for
	// ham the call sign and grid square (at least 4 characters, e.g. FN31),
	// for GMRS the call sign, for FRS nothing.
	bool station_complete() const;

	// What is still missing for station_complete(), e.g. {"call sign"}.
	QStringList station_missing() const;

	QString &call_sign_for(RadioService s);

	const QString &call_sign_for(RadioService s) const;

	// The call sign of the selected service (empty if none is set).
	QString call_sign() const {
		return call_sign_for(service);
	}

	void set_call_sign(const QString &call) {
		call_sign_for(service) = call;
	}

	// The channel of the selected service (empty for ham, which uses bands).
	QString channel() const {
		return service == RadioService::GMRS ? gmrs_channel : service == RadioService::FRS ? frs_channel : QString();
	}

	void set_channel(const QString &name) {
		if (service == RadioService::GMRS)
			gmrs_channel = name;
		else if (service == RadioService::FRS)
			frs_channel = name;
	}

	// The grid square, which only ham uses (macros, display, ADIF).
	QString station_grid() const {
		return service == RadioService::Ham ? my_grid : QString();
	}

	// The call sign transmitted in the header: the service's own, or
	// ANONYMOUS for an FRS station without one.
	QString tx_call_sign() const;

	// QSO logging (ADIF log, Log QSO, bands and presets) is for ham only.
	bool qso_logging() const {
		return service == RadioService::Ham;
	}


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
	QString info;  // "Received", "Transmitted", "Got ping", ...
	QString text;  // message body, empty for info lines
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

// One-time copy of settings and macros from one of the app's earlier
// identities (OrthoGram, Rattlegram desktop) into ChatterGram's, if
// ChatterGram has none yet. The old store is left untouched. Returns true if
// anything was copied.
bool migrate_settings(QSettings &from);

// The settings store of OrthoGram, as ChatterGram was called before.
QString orthogram_settings_organization();

// The settings store of the earlier Rattlegram desktop build.
QString legacy_settings_organization();

}
