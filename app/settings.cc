/*
Persistent application settings
*/

#include "settings.hh"

#include "serial_gps.hh"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QObject>
#include <QSettings>
#include <QStandardPaths>

#include "adif.hh"

#include <algorithm>

namespace chattergram {

namespace {

constexpr int kBandwidth = 1600;

bool valid_channel(int c, bool decoder) {
	return c >= 0 && c <= 4 && (decoder || c != static_cast<int>(Channel::Sum));
}

void load_audio(QSettings &s, const QString &group, AudioSettings &a, bool decoder) {
	s.beginGroup(group);
	a.device = s.value("device", a.device).toString();
	a.rate = s.value("rate", a.rate).toInt();
	int c = s.value("channel", static_cast<int>(a.channel)).toInt();
	if (valid_channel(c, decoder))
		a.channel = static_cast<Channel>(c);
	s.endGroup();
}

void save_audio(QSettings &s, const QString &group, const AudioSettings &a) {
	s.beginGroup(group);
	s.setValue("device", a.device);
	s.setValue("rate", a.rate);
	s.setValue("channel", static_cast<int>(a.channel));
	s.endGroup();
}

}

bool valid_station_grid(const QString &grid) {
	return grid.size() >= 4 && valid_gridsquare(grid.toStdString());
}

void force_upper_case(QLineEdit *edit) {
	QObject::connect(edit, &QLineEdit::textEdited, edit, [edit](const QString &text) {
		QString upper = text.toUpper();
		if (upper == text)
			return;
		int cursor = edit->cursorPosition();
		edit->setText(upper);
		edit->setCursorPosition(cursor);
	});
}

QStringList Settings::station_missing() const {
	QStringList missing;
	if (!validate_call_sign(call_sign.toStdString()).empty())
		missing << QObject::tr("call sign");
	// The grid square is optional, but one that is set must be usable.
	if (!my_grid.isEmpty() && !valid_station_grid(my_grid))
		missing << QObject::tr("grid square");
	return missing;
}

bool Settings::station_complete() const {
	return station_missing().isEmpty();
}

int Settings::max_carrier() const {
	return ultrasonic ? (output.rate - kBandwidth) / 2 : 3000;
}

int Settings::min_carrier() const {
	return output.channel == Channel::Analytic ? -max_carrier() : 1000;
}

void Settings::sanitize() {
	recording_limits.max_files = std::clamp(recording_limits.max_files, kMinRecordings, kMaxRecordings);
	recording_limits.max_megabytes = std::clamp(recording_limits.max_megabytes, kMinRecordingMb, kMaxRecordingMb);
	Settings defaults;
	call_sign = call_sign.trimmed().toUpper();
	// "ANONYMOUS" was the placeholder of earlier builds and Rattlegram, not a
	// call sign; make the user enter their own.
	if (!validate_call_sign(call_sign.toStdString()).empty() || call_sign == "ANONYMOUS")
		call_sign = defaults.call_sign;
	if (!rate_supported(output.rate))
		output.rate = defaults.output.rate;
	if (!rate_supported(input.rate))
		input.rate = defaults.input.rate;
	if (output.channel == Channel::Sum)
		output.channel = Channel::Mono;
	if (carrier_frequency < min_carrier() || carrier_frequency > max_carrier())
		carrier_frequency = defaults.carrier_frequency;
	carrier_frequency -= carrier_frequency % 50;
	static const int noise[] = {0, 1, 3, 6, 11, 22};
	if (std::find(std::begin(noise), std::end(noise), noise_symbols) == std::end(noise))
		noise_symbols = defaults.noise_symbols;
	if (!my_grid.isEmpty() && !valid_gridsquare(my_grid.toStdString()))
		my_grid.clear();
	if (my_grid.size() >= 2)
		my_grid = my_grid.left(2).toUpper() + my_grid.mid(2, 2) + my_grid.mid(4, 2).toLower() + my_grid.mid(6);
	if (radio_freq_mhz < 0 || radio_freq_mhz > 300000)
		radio_freq_mhz = 0;
	// Only bands of the selected plan can be chosen in the main window; any
	// other comes with a typed frequency (QSO row).
	if (!band.isEmpty() && !band_presets(band_plan, band.toStdString()) &&
			adif_band(radio_freq_mhz) != band.toStdString())
		band.clear();
	ptt.port = ptt.port.trimmed();
	ptt.gpio = std::clamp(ptt.gpio, kCm108MinGpio, kCm108MaxGpio);
	ptt.lead_ms = std::clamp(ptt.lead_ms, 0, kPttMaxDelayMs);
	ptt.tail_ms = std::clamp(ptt.tail_ms, 0, kPttMaxDelayMs);
	gps.port = gps.port.trimmed();
	if (!std::count(gps_baud_rates().begin(), gps_baud_rates().end(), gps.baud))
		gps.baud = kGpsDefaultBaud;
	message_log_path = message_log_path.trimmed();
	if (!message_log_path.isEmpty() && !message_log_path.endsWith(".txt", Qt::CaseInsensitive))
		message_log_path += ".txt";
}

Settings Settings::load() {
	QSettings s;
	Settings r;
	// Ham only. The GMRS/FRS settings of 0.1.4-0.1.14 ("service",
	// "gmrsCallSign", "frsCallSign", "adif/gmrsChannel", ...) are left
	// untouched and ignored.
	r.call_sign = s.value("callSign").toString();
	load_audio(s, "output", r.output, false);
	load_audio(s, "input", r.input, true);
	r.carrier_frequency = s.value("carrierFrequency", r.carrier_frequency).toInt();
	r.ultrasonic = s.value("ultrasonic", std::abs(r.carrier_frequency) > 3000).toBool();
	r.noise_symbols = s.value("noiseSymbols", r.noise_symbols).toInt();
	r.fancy_header = s.value("fancyHeader", r.fancy_header).toBool();
	r.keep_awake = s.value("keepAwake", r.keep_awake).toBool();
	r.call_alert = s.value("callAlert", r.call_alert).toBool();
	s.beginGroup("debug");
	r.debug_mode = s.value("enabled", r.debug_mode).toBool();
	QString rec = s.value("record", "failed").toString();
	r.recording = rec == "all" ? Recording::All : rec == "off" ? Recording::Off : Recording::Failed;
	r.recording_limits.max_files = s.value("maxRecordings", r.recording_limits.max_files).toInt();
	r.recording_limits.max_megabytes = s.value("maxMegabytes", r.recording_limits.max_megabytes).toInt();
	s.endGroup();
	r.alert_device = s.value("callAlertDevice").toString();
	s.beginGroup("ptt");
	PttMethod method = PttMethod::None;
	if (parse_ptt_method(s.value("method", "none").toString().toStdString(), method))
		r.ptt.method = method;
	r.ptt.port = s.value("port", r.ptt.port).toString();
	r.ptt.gpio = s.value("gpio", r.ptt.gpio).toInt();
	r.ptt.lead_ms = s.value("leadMs", r.ptt.lead_ms).toInt();
	r.ptt.tail_ms = s.value("tailMs", r.ptt.tail_ms).toInt();
	s.endGroup();
	s.beginGroup("gps");
	r.gps.port = s.value("port", r.gps.port).toString();
	r.gps.baud = s.value("baud", r.gps.baud).toInt();
	s.endGroup();
	// The transmit pane starts empty; drop drafts saved by older builds.
	s.remove("draftText");
	QString look = s.value("appearance").toString();
	r.appearance = look == "light" ? Appearance::Light : look == "dark" ? Appearance::Dark : Appearance::System;
	s.beginGroup("adif");
	// "logMessages" replaces the old "enabled" key, which meant the same
	// thing but defaulted to on; start everyone with the new default.
	r.adif_log_messages = s.value("logMessages", r.adif_log_messages).toBool();
	s.remove("enabled");
	r.adif_path = s.value("path", r.adif_path).toString();
	r.adif_log_sent = s.value("logSent", r.adif_log_sent).toBool();
	r.radio_freq_mhz = s.value("radioFrequency", r.radio_freq_mhz).toDouble();
	r.band = s.value("band", r.band).toString();
	// Only the US band plan is offered for now: a saved Region 1 choice falls
	// back to it, so no out-of-band presets for US stations.
	r.band_plan = BandPlan::US;
	r.my_grid = s.value("myGrid", r.my_grid).toString();
	s.endGroup();
	r.message_log_path = s.value("messageLog/path", r.message_log_path).toString();
	r.sanitize();
	return r;
}

void Settings::save() const {
	QSettings s;
	s.setValue("callSign", call_sign);
	save_audio(s, "output", output);
	save_audio(s, "input", input);
	s.setValue("carrierFrequency", carrier_frequency);
	s.setValue("ultrasonic", ultrasonic);
	s.setValue("noiseSymbols", noise_symbols);
	s.setValue("fancyHeader", fancy_header);
	s.setValue("keepAwake", keep_awake);
	s.setValue("callAlert", call_alert);
	s.beginGroup("debug");
	s.setValue("enabled", debug_mode);
	s.setValue("record", recording == Recording::All ? "all" : recording == Recording::Off ? "off" : "failed");
	s.setValue("maxRecordings", recording_limits.max_files);
	s.setValue("maxMegabytes", recording_limits.max_megabytes);
	s.endGroup();
	s.setValue("callAlertDevice", alert_device);
	s.beginGroup("ptt");
	s.setValue("method", ptt_method_name(ptt.method));
	s.setValue("port", ptt.port);
	s.setValue("gpio", ptt.gpio);
	s.setValue("leadMs", ptt.lead_ms);
	s.setValue("tailMs", ptt.tail_ms);
	s.endGroup();
	s.beginGroup("gps");
	s.setValue("port", gps.port);
	s.setValue("baud", gps.baud);
	s.endGroup();
	s.setValue("appearance", appearance == Appearance::Light ? "light" : appearance == Appearance::Dark ? "dark" : "system");
	s.beginGroup("adif");
	s.setValue("logMessages", adif_log_messages);
	s.setValue("path", adif_path);
	s.setValue("logSent", adif_log_sent);
	s.setValue("radioFrequency", radio_freq_mhz);
	s.setValue("band", band);
	s.setValue("bandPlan", band_plan == BandPlan::IARU_R1 ? "IARU_R1" : "US");
	s.setValue("myGrid", my_grid);
	s.endGroup();
	s.setValue("messageLog/path", message_log_path);
}

QString Settings::default_adif_path() {
	QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
	if (docs.isEmpty())
		docs = QDir::homePath();
	return QDir(docs).filePath("ChatterGram/chattergram.adif");
}

QString Settings::recordings_dir() {
	return QFileInfo(default_adif_path()).dir().filePath("Recordings");
}

QString Settings::adifPath() const {
	return adif_path.isEmpty() ? default_adif_path() : adif_path;
}

QString Settings::default_message_log_path() const {
	return QFileInfo(adifPath()).absoluteDir().filePath("chattergram-messages.txt");
}

QString Settings::messageLogPath() const {
	return message_log_path.isEmpty() ? default_message_log_path() : message_log_path;
}

QString message_log_line(const LogEntry &e) {
	QString info = e.info;
	info.replace("\n", "\n    ");
	QString line = e.time.toUTC().toString("yyyy-MM-dd HH:mm:ss") + "Z  " + (e.call.isEmpty() ? "-" : e.call) + "  " + info;
	if (!e.text.isEmpty()) {
		QString body = e.text;
		body.replace("\r\n", "\n").replace('\r', '\n').replace("\n", "\n    ");
		line += ": " + body;
	}
	return line + '\n';
}

bool append_message_log(const QString &path, const LogEntry &e, QString &err) {
	QFileInfo info(path);
	QDir().mkpath(info.absolutePath());
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
		err = f.errorString();
		return false;
	}
	if (f.write(message_log_line(e).toUtf8()) < 0) {
		err = f.errorString();
		return false;
	}
	return true;
}

void forget_saved_log() {
	QSettings s;
	s.remove("log");
	s.remove("messages");  // format of earlier builds
}

int accepted_notice_version() {
	return QSettings().value("noticeAccepted", 0).toInt();
}

void set_accepted_notice_version(int version) {
	QSettings().setValue("noticeAccepted", version);
}

}
