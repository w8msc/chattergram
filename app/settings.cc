/*
Persistent application settings
*/

#include "settings.hh"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QObject>
#include <QSettings>
#include <QStandardPaths>

#include "adif.hh"

#include <algorithm>
#include <utility>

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

QString radio_service_name(RadioService service) {
	switch (service) {
		case RadioService::Ham: return QObject::tr("Amateur radio (ham)");
		case RadioService::GMRS: return QObject::tr("GMRS");
		case RadioService::FRS: return QObject::tr("FRS");
	}
	return {};
}

const std::vector<RadioChannel> &radio_channels(RadioService service) {
	static const std::vector<RadioChannel> none;
	switch (service) {
		case RadioService::FRS: return service_channels(PersonalRadioService::FRS);
		case RadioService::GMRS: return service_channels(PersonalRadioService::GMRS);
		case RadioService::Ham: break;
	}
	return none;
}

QString &Settings::call_sign_for(RadioService s) {
	return s == RadioService::GMRS ? gmrs_call_sign : s == RadioService::FRS ? frs_call_sign : ham_call_sign;
}

const QString &Settings::call_sign_for(RadioService s) const {
	return s == RadioService::GMRS ? gmrs_call_sign : s == RadioService::FRS ? frs_call_sign : ham_call_sign;
}

QStringList Settings::station_missing() const {
	QStringList missing;
	if (service != RadioService::FRS && !validate_call_sign(call_sign().toStdString()).empty())
		missing << QObject::tr("call sign");
	if (service == RadioService::Ham && !valid_station_grid(my_grid))
		missing << QObject::tr("grid square");
	return missing;
}

QString Settings::tx_call_sign() const {
	if (call_sign().isEmpty() && service == RadioService::FRS)
		return kAnonymousCall;
	return call_sign();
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
	Settings defaults;
	// "ANONYMOUS" was the placeholder of earlier builds and Rattlegram, not a
	// call sign. No call sign is stored as empty: FRS then sends ANONYMOUS
	// (tx_call_sign()), ham and GMRS ask for the real one.
	for (QString *call : {&ham_call_sign, &gmrs_call_sign, &frs_call_sign}) {
		*call = call->trimmed().toUpper();
		if (!validate_call_sign(call->toStdString()).empty() || *call == kAnonymousCall)
			call->clear();
	}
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
	// Each channel must exist in its service (FRS has no repeater channels).
	for (auto [r, channel] : {std::pair{RadioService::GMRS, &gmrs_channel}, {RadioService::FRS, &frs_channel}}) {
		const auto &channels = radio_channels(r);
		if (std::none_of(channels.begin(), channels.end(), [&](const RadioChannel &c) { return *channel == c.name.c_str(); }))
			channel->clear();
	}
	// Only bands of the selected plan can be chosen in the main window.
	if (!band.isEmpty() && !band_presets(band_plan, band.toStdString()))
		band.clear();
	if (radio_freq_mhz < 0 || radio_freq_mhz > 300000)
		radio_freq_mhz = 0;
	ptt.port = ptt.port.trimmed();
	ptt.gpio = std::clamp(ptt.gpio, kCm108MinGpio, kCm108MaxGpio);
	ptt.lead_ms = std::clamp(ptt.lead_ms, 0, kPttMaxDelayMs);
	ptt.tail_ms = std::clamp(ptt.tail_ms, 0, kPttMaxDelayMs);
	repeater_delay = std::clamp(repeater_delay, 0, 60);
	repeater_debounce = std::clamp(repeater_debounce, 0, 3600);
	message_log_path = message_log_path.trimmed();
	if (!message_log_path.isEmpty() && !message_log_path.endsWith(".txt", Qt::CaseInsensitive))
		message_log_path += ".txt";
}

Settings Settings::load() {
	QSettings s;
	Settings r;
	QString service = s.value("service").toString();
	r.service = service == "gmrs" ? RadioService::GMRS : service == "frs" ? RadioService::FRS : RadioService::Ham;
	// "callSign" is the ham call (it was the only one before 0.1.6). Until
	// then a GMRS or FRS call sign overwrote it, so a store from then whose
	// service is GMRS or FRS holds that service's call: move it there.
	r.ham_call_sign = s.value("callSign").toString();
	r.gmrs_call_sign = s.value("gmrsCallSign").toString();
	r.frs_call_sign = s.value("frsCallSign").toString();
	if (!s.contains("gmrsCallSign") && !s.contains("frsCallSign") && r.service != RadioService::Ham) {
		r.call_sign_for(r.service) = r.ham_call_sign;
		r.ham_call_sign.clear();
	}
	load_audio(s, "output", r.output, false);
	load_audio(s, "input", r.input, true);
	r.carrier_frequency = s.value("carrierFrequency", r.carrier_frequency).toInt();
	r.ultrasonic = s.value("ultrasonic", std::abs(r.carrier_frequency) > 3000).toBool();
	r.noise_symbols = s.value("noiseSymbols", r.noise_symbols).toInt();
	r.fancy_header = s.value("fancyHeader", r.fancy_header).toBool();
	s.beginGroup("ptt");
	PttMethod method = PttMethod::None;
	if (parse_ptt_method(s.value("method", "none").toString().toStdString(), method))
		r.ptt.method = method;
	r.ptt.port = s.value("port", r.ptt.port).toString();
	r.ptt.gpio = s.value("gpio", r.ptt.gpio).toInt();
	r.ptt.lead_ms = s.value("leadMs", r.ptt.lead_ms).toInt();
	r.ptt.tail_ms = s.value("tailMs", r.ptt.tail_ms).toInt();
	s.endGroup();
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
	r.gmrs_channel = s.value("gmrsChannel").toString();
	r.frs_channel = s.value("frsChannel").toString();
	// 0.1.5 kept one channel for both services; it belongs to the saved one.
	if (s.contains("channel")) {
		r.set_channel(s.value("channel").toString());
		s.remove("channel");
	}
	r.band_plan = s.value("bandPlan").toString() == "IARU_R1" ? BandPlan::IARU_R1 : BandPlan::US;
	r.my_grid = s.value("myGrid", r.my_grid).toString();
	s.endGroup();
	r.message_log_path = s.value("messageLog/path", r.message_log_path).toString();
	r.sanitize();
	return r;
}

void Settings::save() const {
	QSettings s;
	s.setValue("service", service == RadioService::GMRS ? "gmrs" : service == RadioService::FRS ? "frs" : "ham");
	s.setValue("callSign", ham_call_sign);
	s.setValue("gmrsCallSign", gmrs_call_sign);
	s.setValue("frsCallSign", frs_call_sign);
	save_audio(s, "output", output);
	save_audio(s, "input", input);
	s.setValue("carrierFrequency", carrier_frequency);
	s.setValue("ultrasonic", ultrasonic);
	s.setValue("noiseSymbols", noise_symbols);
	s.setValue("fancyHeader", fancy_header);
	s.beginGroup("ptt");
	s.setValue("method", ptt_method_name(ptt.method));
	s.setValue("port", ptt.port);
	s.setValue("gpio", ptt.gpio);
	s.setValue("leadMs", ptt.lead_ms);
	s.setValue("tailMs", ptt.tail_ms);
	s.endGroup();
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
	s.setValue("gmrsChannel", gmrs_channel);
	s.setValue("frsChannel", frs_channel);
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
	QString line = e.time.toUTC().toString("yyyy-MM-dd HH:mm:ss") + "Z  " + (e.call.isEmpty() ? "-" : e.call) + "  " + e.info;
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

QString orthogram_settings_organization() {
	// ChatterGram was previously called OrthoGram: organization
	// "OrthoGram", domain "orthogram.org" (org.orthogram.OrthoGram.plist).
#ifdef Q_OS_MACOS
	return QStringLiteral("orthogram.org");
#else
	return QStringLiteral("OrthoGram");
#endif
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
	// Keep appending to the existing log rather than starting a new file:
	// the default log locations of OrthoGram and the Rattlegram build.
	if (to.value("adif/path").toString().isEmpty()) {
		QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
		QDir dir(docs.isEmpty() ? QDir::homePath() : docs);
		for (const char *old : {"OrthoGram/orthogram.adif", "Rattlegram/rattlegram.adi"}) {
			QString old_log = dir.filePath(old);
			if (QFile::exists(old_log)) {
				to.setValue("adif/path", old_log);
				break;
			}
		}
	}
	to.sync();
	return true;
}

void forget_saved_log() {
	QSettings s;
	s.remove("log");
	s.remove("messages");  // format of earlier builds
}

}
