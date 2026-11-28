/*
Persistent application settings
*/

#include "settings.hh"

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>

#include "adif.hh"

#include <algorithm>

namespace orthogram {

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

int Settings::max_carrier() const {
	return ultrasonic ? (output.rate - kBandwidth) / 2 : 3000;
}

int Settings::min_carrier() const {
	return output.channel == Channel::Analytic ? -max_carrier() : 1000;
}

void Settings::sanitize() {
	Settings defaults;
	if (!validate_call_sign(call_sign.toStdString()).empty())
		call_sign = defaults.call_sign;
	call_sign = call_sign.toUpper();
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
	// Only bands of the selected plan can be chosen in the main window.
	if (!band.isEmpty() && !band_presets(band_plan, band.toStdString()))
		band.clear();
	if (radio_freq_mhz < 0 || radio_freq_mhz > 300000)
		radio_freq_mhz = 0;
	repeater_delay = std::clamp(repeater_delay, 0, 60);
	repeater_debounce = std::clamp(repeater_debounce, 0, 3600);
}

Settings Settings::load() {
	QSettings s;
	Settings r;
	r.call_sign = s.value("callSign", r.call_sign).toString();
	load_audio(s, "output", r.output, false);
	load_audio(s, "input", r.input, true);
	r.carrier_frequency = s.value("carrierFrequency", r.carrier_frequency).toInt();
	r.ultrasonic = s.value("ultrasonic", std::abs(r.carrier_frequency) > 3000).toBool();
	r.noise_symbols = s.value("noiseSymbols", r.noise_symbols).toInt();
	r.fancy_header = s.value("fancyHeader", r.fancy_header).toBool();
	r.repeater = s.value("repeaterMode", r.repeater).toBool();
	r.repeater_delay = s.value("repeaterDelay", r.repeater_delay).toInt();
	r.repeater_debounce = s.value("repeaterDebounce", r.repeater_debounce).toInt();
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
	r.band_plan = s.value("bandPlan").toString() == "IARU_R1" ? BandPlan::IARU_R1 : BandPlan::US;
	r.my_grid = s.value("myGrid", r.my_grid).toString();
	s.endGroup();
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
	s.setValue("repeaterMode", repeater);
	s.setValue("repeaterDelay", repeater_delay);
	s.setValue("repeaterDebounce", repeater_debounce);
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
}

QString Settings::default_adif_path() {
	QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
	if (docs.isEmpty())
		docs = QDir::homePath();
	return QDir(docs).filePath("OrthoGram/orthogram.adi");
}

QString Settings::adifPath() const {
	return adif_path.isEmpty() ? default_adif_path() : adif_path;
}

namespace {

QString kind_name(LogEntry::Kind k) {
	switch (k) {
		case LogEntry::Kind::Received:
			return "rx";
		case LogEntry::Kind::Sent:
			return "tx";
		case LogEntry::Kind::Info:
			break;
	}
	return "info";
}

LogEntry::Kind kind_from(const QString &s) {
	if (s == "rx")
		return LogEntry::Kind::Received;
	if (s == "tx")
		return LogEntry::Kind::Sent;
	return LogEntry::Kind::Info;
}

// Earlier builds stored "yyyy-MM-dd HH:mm:ss - CALL - info[:\nmessage]",
// newest first, like the Android app.
QList<LogEntry> migrate(const QStringList &old) {
	QList<LogEntry> log;
	for (const QString &entry : old) {
		QString header = entry.section('\n', 0, 0);
		QString body = entry.section('\n', 1);
		QStringList parts = header.split(" - ");
		if (parts.size() < 3)
			continue;
		LogEntry e;
		e.time = QDateTime::fromString(parts[0], "yyyy-MM-dd HH:mm:ss");
		e.call = parts[1];
		e.info = parts.mid(2).join(" - ");
		if (e.info.endsWith(':'))
			e.info.chop(1);
		e.text = body;
		bool sent = e.info == "Transmitted" || e.info == "Sent ping" || e.info == "Repeated";
		e.kind = sent ? LogEntry::Kind::Sent : body.isEmpty() ? LogEntry::Kind::Info : LogEntry::Kind::Received;
		log.prepend(e);
	}
	return log;
}

}

QString legacy_settings_organization() {
	// Earlier builds used organization "aicodix", domain "aicodix.de". macOS
	// stores settings by domain (de.aicodix.Rattlegram.plist), elsewhere by
	// organization (~/.config/aicodix/Rattlegram.conf).
#ifdef Q_OS_MACOS
	return QStringLiteral("aicodix.de");
#else
	return QStringLiteral("aicodix");
#endif
}

bool migrate_settings(QSettings &from) {
	QSettings to;
	// Without this, macOS also reports system-wide preferences as keys.
	to.setFallbacksEnabled(false);
	from.setFallbacksEnabled(false);
	if (!to.allKeys().isEmpty())
		return false;
	const QStringList keys = from.allKeys();
	if (keys.isEmpty())
		return false;
	for (const QString &k : keys)
		to.setValue(k, from.value(k));
	// Keep appending to the existing log rather than starting a new file.
	if (to.value("adif/path").toString().isEmpty()) {
		QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
		QString old_log = QDir(docs.isEmpty() ? QDir::homePath() : docs).filePath("Rattlegram/rattlegram.adi");
		if (QFile::exists(old_log))
			to.setValue("adif/path", old_log);
	}
	to.sync();
	return true;
}

QList<LogEntry> load_log() {
	QSettings s;
	if (!s.contains("log") && s.contains("messages")) {
		QList<LogEntry> log = migrate(s.value("messages").toStringList());
		save_log(log);
		s.remove("messages");
		return log;
	}
	QList<LogEntry> log;
	for (const QVariant &v : s.value("log").toList()) {
		QVariantMap m = v.toMap();
		LogEntry e;
		e.time = m.value("time").toDateTime();
		e.kind = kind_from(m.value("kind").toString());
		e.call = m.value("call").toString();
		e.info = m.value("info").toString();
		e.text = m.value("text").toString();
		log.append(e);
	}
	while (log.size() > kMaxLogEntries)
		log.removeFirst();
	return log;
}

void save_log(const QList<LogEntry> &log) {
	QVariantList list;
	for (const LogEntry &e : log) {
		QVariantMap m;
		m["time"] = e.time;
		m["kind"] = kind_name(e.kind);
		m["call"] = e.call;
		m["info"] = e.info;
		if (!e.text.isEmpty())
			m["text"] = e.text;
		list.append(m);
	}
	QSettings s;
	s.setValue("log", list);
}

}
