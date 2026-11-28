/*
Tests for the desktop app: macro expansion, settings migration, and a smoke test
of the main window rendered offscreen.

Uses its own QSettings domain so the real app's settings are never touched.
Optionally pass a path to save a screenshot of the main window.
*/

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QComboBox>
#include <QGroupBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTextEdit>
#include <QTimeZone>
#include <QTimer>

#include <cmath>
#include <cstdio>
#include <utility>

#include "appearance.hh"
#include "macros.hh"
#include "rx_view.hh"
#include "main_window.hh"
#include "settings.hh"
#include "settings_dialog.hh"

using namespace chattergram;

namespace {

int failures = 0, checks = 0;

#define CHECK(cond, ...) do { \
	++checks; \
	if (!(cond)) { \
		++failures; \
		std::fprintf(stderr, "FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond); \
		std::fprintf(stderr, __VA_ARGS__); \
		std::fputc('\n', stderr); \
	} \
} while (0)

void test_macros() {
	MacroContext ctx;
	ctx.my_call = "N0CALL";
	ctx.my_grid = "FN31pr";
	ctx.their_call = "DL1ABC";
	ctx.last_message = "hello";
	ctx.now = QDateTime(QDate(2026, 11, 27), QTime(9, 5), QTimeZone::utc());

	MacroResult r = expand_macro("<CALL> de <MYCALL> at <UTC> on <UDATE>: <rxmsg>", ctx);
	CHECK(r.text == "DL1ABC de N0CALL at 09:05Z on 2026-11-27: hello", "got '%s'", qPrintable(r.text));
	CHECK(!r.transmit && !r.ping && !r.clear && r.missing.isEmpty(), "unexpected flags");

	r = expand_macro("<CLEAR>CQ de <MYCALL> <FOO> a<b <TX><PING>", ctx);
	CHECK(r.text == "CQ de N0CALL <FOO> a<b ", "unknown tags not kept: '%s'", qPrintable(r.text));
	CHECK(r.transmit && r.ping && r.clear, "action tags not detected");

	r = expand_macro("QTH <MYGRID>, <mygrid4>; <MYGRID5>", ctx);
	CHECK(r.text == "QTH FN31pr, FN31; <MYGRID5>", "grid tags: '%s'", qPrintable(r.text));
	ctx.my_grid.clear();
	r = expand_macro("grid <MYGRID4>", ctx);
	CHECK(r.text == "grid " && r.missing == QStringList{"MYGRID4"}, "missing grid not reported");

	ctx.their_call.clear();
	r = expand_macro("<CALL> de <MYCALL>", ctx);
	CHECK(r.text == " de N0CALL" && r.missing == QStringList{"CALL"}, "missing CALL not reported");

	auto d = default_macros();
	CHECK(d.size() == kMacroCount && !d[0].empty() && d[kMacroCount - 1].empty(), "defaults wrong");
}

void test_settings_migration() {
	QSettings now;
	now.clear();
	QSettings old("chattergram-test-old", "Rattlegram");
	old.clear();
	old.setValue("callSign", "W1AW");
	old.setValue("adif/band", "70cm");
	old.setValue("messages", QStringList{"2026-11-26 22:29:20 - W1AW - Transmitted:\nhi"});
	old.sync();
	CHECK(migrate_settings(old), "nothing migrated");
	CHECK(QSettings().value("callSign").toString() == "W1AW" && QSettings().value("adif/band").toString() == "70cm",
		"settings not copied");
	CHECK(old.value("callSign").toString() == "W1AW", "old store modified");
	old.setValue("callSign", "K1ABC");
	CHECK(!migrate_settings(old) && QSettings().value("callSign").toString() == "W1AW", "migrated twice");
	old.clear();
	now.clear();
}

void test_message_log() {
	LogEntry e;
	e.time = QDateTime(QDate(2026, 11, 27), QTime(21, 30, 5), QTimeZone::utc());
	e.kind = LogEntry::Kind::Received;
	e.call = "DL1ABC";
	e.info = "Received";
	e.text = "line one\r\nline two";
	QString line = message_log_line(e);
	CHECK(line == "2026-11-27 21:30:05Z  DL1ABC  Received: line one\n    line two\n", "line '%s'", qPrintable(line));
	LogEntry ping;
	ping.time = e.time;
	ping.info = "Got ping";
	CHECK(message_log_line(ping) == "2026-11-27 21:30:05Z  -  Got ping\n", "info line '%s'",
		qPrintable(message_log_line(ping)));

	QDir("message_log_test").removeRecursively();
	QString path = QDir::current().absoluteFilePath("message_log_test/sub/messages.txt");
	QString err;
	CHECK(append_message_log(path, e, err) && append_message_log(path, ping, err), "append failed: %s", qPrintable(err));
	QFile f(path);
	CHECK(f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()) == line + message_log_line(ping),
		"message log file contents wrong");
	f.close();
	QDir("message_log_test").removeRecursively();

	Settings st;
	st.adif_path = "/tmp/somewhere/log.adif";
	CHECK(st.messageLogPath() == "/tmp/somewhere/chattergram-messages.txt", "default path '%s'",
		qPrintable(st.messageLogPath()));
	CHECK(Settings().messageLogPath().endsWith("ChatterGram/chattergram-messages.txt"), "default path '%s'",
		qPrintable(Settings().messageLogPath()));
	st.message_log_path = " /tmp/mine/chat ";
	st.sanitize();
	CHECK(st.messageLogPath() == "/tmp/mine/chat.txt", "extension not enforced: '%s'", qPrintable(st.messageLogPath()));
	st.message_log_path = "/tmp/mine/chat.TXT";
	st.sanitize();
	CHECK(st.message_log_path == "/tmp/mine/chat.TXT", "extension doubled");
}

QPushButton *button_starting_with(QWidget *root, const QString &prefix) {
	for (auto *b : root->findChildren<QPushButton *>())
		if (b->text().startsWith(prefix))
			return b;
	return nullptr;
}

}

void test_ptt_settings() {
	Settings a;
	CHECK(a.ptt.method == PttMethod::None, "PTT not off by default");
	a.ptt.method = PttMethod::SerialDtr;
	a.ptt.port = " /dev/ttyACM0 ";
	a.ptt.gpio = 12;
	a.ptt.lead_ms = 250;
	a.ptt.tail_ms = 99999;
	a.sanitize();
	CHECK(a.ptt.port == "/dev/ttyACM0" && a.ptt.gpio == kCm108MaxGpio && a.ptt.tail_ms == kPttMaxDelayMs,
		"PTT sanitize: '%s' %d %d", qPrintable(a.ptt.port), a.ptt.gpio, a.ptt.tail_ms);
	a.save();
	Settings b = Settings::load();
	CHECK(b.ptt == a.ptt, "PTT settings round trip: %d '%s' %d %d %d", static_cast<int>(b.ptt.method),
		qPrintable(b.ptt.port), b.ptt.gpio, b.ptt.lead_ms, b.ptt.tail_ms);
	QSettings s;
	s.setValue("ptt/method", "bogus");
	CHECK(Settings::load().ptt.method == PttMethod::None, "unknown PTT method not ignored");
	s.remove("ptt");
}

bool qso_hidden_main(MainWindow &w) {
	for (auto *g : w.findChildren<QGroupBox *>())
		if (g->title().startsWith("QSO"))
			return g->isHidden();
	return false;
}

void test_radio_services() {
	Settings s;
	CHECK(s.service == RadioService::Ham && s.qso_logging(), "ham is not the default");
	s.service = RadioService::GMRS;
	CHECK(s.station_missing() == QStringList{"call sign"} && !s.qso_logging(), "GMRS needs: %s",
		qPrintable(s.station_missing().join(", ")));
	s.set_call_sign("WRXX123");
	CHECK(s.station_complete() && s.tx_call_sign() == "WRXX123", "GMRS without a grid locked");
	s.service = RadioService::FRS;
	CHECK(s.station_complete() && s.tx_call_sign() == kAnonymousCall, "FRS: '%s'", qPrintable(s.tx_call_sign()));
	s.set_call_sign("BOB");
	CHECK(s.tx_call_sign() == "BOB", "FRS with a call sign");
	s.service = RadioService::Ham;
	CHECK(s.tx_call_sign().isEmpty() && s.station_missing() == (QStringList{"call sign", "grid square"}),
		"ham uses another service's call sign: '%s'", qPrintable(s.tx_call_sign()));

	// Each service keeps its own call sign: setting GMRS leaves ham alone.
	s.set_call_sign("N0CALL");
	s.service = RadioService::GMRS;
	s.set_call_sign("WRXX999");
	CHECK(s.ham_call_sign == "N0CALL" && s.gmrs_call_sign == "WRXX999" && s.frs_call_sign == "BOB",
		"call signs mixed: %s %s %s", qPrintable(s.ham_call_sign), qPrintable(s.gmrs_call_sign),
		qPrintable(s.frs_call_sign));
	s.save();
	Settings l = Settings::load();
	CHECK(l.ham_call_sign == "N0CALL" && l.gmrs_call_sign == "WRXX999" && l.frs_call_sign == "BOB" &&
		l.service == RadioService::GMRS && l.call_sign() == "WRXX999", "call signs not saved per service");

	// Before 0.1.6 a GMRS call sign overwrote the only one, "callSign":
	// with no per-service keys yet, it belongs to the saved service.
	QSettings q;
	q.remove("gmrsCallSign");
	q.remove("frsCallSign");
	q.setValue("callSign", "WRXX123");
	q.setValue("service", "gmrs");
	l = Settings::load();
	CHECK(l.gmrs_call_sign == "WRXX123" && l.ham_call_sign.isEmpty(), "old GMRS call sign not moved: ham '%s' gmrs '%s'",
		qPrintable(l.ham_call_sign), qPrintable(l.gmrs_call_sign));
	q.setValue("service", "ham");
	CHECK(Settings::load().ham_call_sign == "WRXX123", "old ham call sign moved");

	for (RadioService r : {RadioService::GMRS, RadioService::FRS, RadioService::Ham}) {
		s.service = r;
		s.save();
		CHECK(Settings::load().service == r, "service %d not saved", static_cast<int>(r));
	}
	q.setValue("service", "bogus");
	CHECK(Settings::load().service == RadioService::Ham, "unknown service not ham");
	for (const char *k : {"service", "callSign", "gmrsCallSign", "frsCallSign"})
		q.remove(k);
}

void test_dialog_call_signs() {
	Settings st;
	st.ham_call_sign = "N0CALL";
	st.gmrs_call_sign = "WRXX123";
	SettingsDialog dialog(st, {"Default"}, {"Default"}, "test");
	QLineEdit *call = nullptr;
	for (auto *e : dialog.findChildren<QLineEdit *>())
		if (e->text() == "N0CALL")
			call = e;
	QComboBox *service = nullptr;
	for (auto *c : dialog.findChildren<QComboBox *>())
		if (c->findText("GMRS") >= 0)
			service = c;
	CHECK(call && service, "dialog call sign or service missing");
	if (!call || !service)
		return;
	service->setCurrentIndex(service->findText("GMRS"));
	CHECK(call->text() == "WRXX123", "GMRS call sign not shown: '%s'", qPrintable(call->text()));
	QLineEdit *grid = nullptr;
	for (auto *e : dialog.findChildren<QLineEdit *>())
		if (e->placeholderText().startsWith("required, e.g. FN31"))
			grid = e;
	CHECK(grid && grid->isHidden(), "grid square shown for GMRS");
	call->setText("WRXX456");
	service->setCurrentIndex(service->findText("FRS"));
	CHECK(call->text().isEmpty(), "FRS shows another call sign: '%s'", qPrintable(call->text()));
	service->setCurrentIndex(service->findText("Amateur radio (ham)"));
	CHECK(call->text() == "N0CALL", "ham call sign changed: '%s'", qPrintable(call->text()));
	CHECK(grid && !grid->isHidden(), "grid square hidden for ham");
	call->setText("N0NEW");
	Settings out = dialog.settings();
	CHECK(out.ham_call_sign == "N0NEW" && out.gmrs_call_sign == "WRXX456" && out.frs_call_sign.isEmpty() &&
		out.service == RadioService::Ham, "dialog result: %s %s '%s'", qPrintable(out.ham_call_sign),
		qPrintable(out.gmrs_call_sign), qPrintable(out.frs_call_sign));
}

void test_service_macros() {
	CHECK(default_macros(RadioService::Ham)[0].label == "CQ", "ham F1");
	CHECK(default_macros(RadioService::GMRS)[0].label == "Calling" && default_macros(RadioService::FRS)[0].label == "Calling",
		"GMRS/FRS F1");
	for (RadioService r : {RadioService::Ham, RadioService::GMRS, RadioService::FRS})
		CHECK(default_macros(r).size() == kMacroCount, "default macro count");
	QList<Macro> ham = default_macros(RadioService::Ham);
	ham[0] = {"Mine", "ham only"};
	save_macros(ham, RadioService::Ham);
	QList<Macro> gmrs = default_macros(RadioService::GMRS);
	gmrs[0] = {"Base", "gmrs only"};
	save_macros(gmrs, RadioService::GMRS);
	CHECK(load_macros(RadioService::Ham)[0].text == "ham only" && load_macros(RadioService::GMRS)[0].text == "gmrs only" &&
		load_macros(RadioService::FRS)[0].label == "Calling", "macros not kept per service");
	for (const char *k : {"macros", "gmrsMacros", "frsMacros"})
		QSettings().remove(k);
}

void test_qso_time_entry() {
	CHECK(normalize_qso_date("20261128") == "2026-11-28", "date digits");
	CHECK(normalize_qso_date("2026-11-28") == "2026-11-28", "date kept");
	CHECK(normalize_qso_date(" 2026-1128 ") == "2026-11-28", "date half separated");
	CHECK(normalize_qso_date("2026-11") == "2026-11", "short date changed");
	CHECK(normalize_qso_time("1430") == "14:30:00", "hhmm: '%s'", qPrintable(normalize_qso_time("1430")));
	CHECK(normalize_qso_time("143005") == "14:30:05", "hhmmss");
	CHECK(normalize_qso_time("14:30") == "14:30:00", "hh:mm");
	CHECK(normalize_qso_time("14:30:05") == "14:30:05", "time kept");
	CHECK(normalize_qso_time("143") == "143" && normalize_qso_time("").isEmpty(), "partial time changed");
}

void test_station_required() {
	Settings a;
	CHECK(a.call_sign().isEmpty() && a.my_grid.isEmpty(), "station not blank by default");
	CHECK(!a.station_complete() && a.station_missing().size() == 2, "blank station can transmit");
	a.set_call_sign("n0call");
	a.sanitize();
	CHECK(a.call_sign() == "N0CALL" && a.station_missing() == QStringList{"grid square"}, "missing: %s",
		qPrintable(a.station_missing().join(", ")));
	a.my_grid = "FN";
	a.sanitize();
	CHECK(!a.station_complete(), "2 character grid accepted for transmitting");
	a.my_grid = "fn31PR";
	a.sanitize();
	CHECK(a.station_complete() && a.my_grid == "FN31pr", "complete station locked: '%s'", qPrintable(a.my_grid));
	a.save();
	Settings b = Settings::load();
	CHECK(b.call_sign() == "N0CALL" && b.my_grid == "FN31pr" && b.station_complete(), "station not saved");
	// The placeholder of earlier builds is not a call sign.
	QSettings().setValue("callSign", "ANONYMOUS");
	CHECK(Settings::load().call_sign().isEmpty(), "ANONYMOUS kept as call sign");
	QSettings().remove("callSign");
	QSettings().remove("adif/myGrid");
}

int main(int argc, char **argv) {
	qputenv("QT_QPA_PLATFORM", "offscreen");
	QApplication app(argc, argv);
	QApplication::setOrganizationName("chattergram-test");
	QApplication::setApplicationName("ChatterGramTest");
	qRegisterMetaType<Event>();
	qRegisterMetaType<AudioSettings>();
	qRegisterMetaType<EncoderSettings>();
	qRegisterMetaType<PttSettings>();

	test_macros();
	test_settings_migration();
	test_message_log();
	test_ptt_settings();
	test_station_required();
	test_qso_time_entry();
	test_radio_services();
	test_dialog_call_signs();
	test_service_macros();

	CHECK(call_sign_from_text("dl1abc") == "DL1ABC", "plain");
	CHECK(call_sign_from_text("  DL1ABC: ") == "DL1ABC", "punctuation: '%s'", qPrintable(call_sign_from_text("  DL1ABC: ")));
	CHECK(call_sign_from_text("(N0CALL),") == "N0CALL", "brackets");
	CHECK(call_sign_from_text("DL1ABC de N0CALL").isEmpty(), "multiple words accepted");
	CHECK(call_sign_from_text("TOOLONGCALL").isEmpty(), "10 chars accepted");
	CHECK(call_sign_from_text("DL1ABC/P").isEmpty(), "slash accepted");
	CHECK(call_sign_from_text("Łódź").isEmpty(), "non-ASCII accepted");
	CHECK(call_sign_from_text("").isEmpty(), "empty accepted");
	CHECK(call_sign_from_text("59").isEmpty() && call_sign_from_text("73!").isEmpty(), "bare number accepted as call");

	CHECK(grid_from_text("jo62QM,") == "JO62qm", "grid: '%s'", qPrintable(grid_from_text("jo62QM,")));
	CHECK(grid_from_text("(FN31)") == "FN31" && grid_from_text("FN31pr42") == "FN31pr42", "grid variants");
	CHECK(grid_from_text("JO6").isEmpty() && grid_from_text("ZZ99").isEmpty() && grid_from_text("hello").isEmpty(),
		"invalid grid accepted");

	CHECK(rst_from_text("59") == "59" && rst_from_text(" 599.") == "599", "plain rst");
	CHECK(rst_from_text("-12,") == "-12" && rst_from_text("(+05)") == "+05", "signed rst: '%s' '%s'",
		qPrintable(rst_from_text("-12,")), qPrintable(rst_from_text("(+05)")));
	CHECK(rst_from_text("5999").isEmpty() && rst_from_text("59dB").isEmpty() && rst_from_text("JO62").isEmpty(),
		"invalid rst accepted");

	{
		QSettings s;
		s.setValue("callSign", "N0CALL");
		s.setValue("adif/myGrid", "FN31pr");
		s.setValue("draftText", "left over from an old build");
		s.setValue("qso/call", "OLD1CALL");
		s.setValue("qso/date", "2020-01-01");
		s.setValue("qso/start", "12:00:00");
		s.setValue("qso/rstSent", "59");
		s.setValue("qso/grid", "FN31");
		s.setValue("log", QVariantList{QVariantMap{{"kind", "tx"}, {"call", "OLD1CALL"}, {"text", "old history"}}});
		s.setValue("messages", QStringList{"2026-11-26 22:29:20 - OLD1CALL - Transmitted:\nold history"});
		QFile::remove("app_test_log.adif");
		s.setValue("adif/path", QDir::current().absoluteFilePath("app_test_log.adif"));
	}
	MainWindow window;
	window.resize(820, 760);
	window.show();

	auto *tx = window.findChild<QPlainTextEdit *>();
	auto *other = window.findChild<QLineEdit *>("otherCall");
	CHECK(tx && other, "transmit pane or call field missing");
	CHECK(tx && tx->toPlainText().isEmpty(), "transmit pane not empty at startup");
	CHECK(other && other->text().isEmpty(), "other station call sign not blank at startup: '%s'",
		other ? qPrintable(other->text()) : "");
	for (auto *e : window.findChildren<QLineEdit *>())
		CHECK(QString(e->text()).remove(QChar('-')).remove(QChar(':')).trimmed().isEmpty(), "field '%s' not blank at startup: '%s'",
			qPrintable(e->placeholderText()), qPrintable(e->text()));
	CHECK(!QSettings().contains("qso/date") && !QSettings().contains("qso/grid"), "old QSO fields not removed");
	CHECK(!QSettings().contains("draftText"), "old draft not removed");
	auto *rx = window.findChild<QTextEdit *>();
	CHECK(rx && rx->toPlainText().isEmpty(), "receive pane not empty at startup: '%s'",
		rx ? qPrintable(rx->toPlainText()) : "");
	CHECK(!QSettings().contains("log") && !QSettings().contains("messages"), "saved history not removed");
	CHECK(window.findChildren<QPushButton *>().size() >= kMacroCount + 4, "macro buttons missing");
	{
		QPushButton *send = button_starting_with(&window, "Transmit");
		CHECK(send && send->isEnabled(), "Transmit locked with call sign and grid set");
	}
	{
		// Without a grid square transmitting stays locked. The window is gone
		// before the event loop runs, so its startup prompt never shows.
		QSettings().remove("adif/myGrid");
		MainWindow locked;
		QPushButton *send = button_starting_with(&locked, "Transmit");
		QPushButton *ping = button_starting_with(&locked, "Ping");
		CHECK(send && !send->isEnabled() && ping && !ping->isEnabled(), "Transmit not locked without a grid square");
		bool label = false;
		for (auto *l : locked.findChildren<QLabel *>())
			label |= l->text().startsWith("Transmit locked");
		CHECK(label, "no locked notice in the station bar");
		QSettings().setValue("adif/myGrid", "FN31pr");
	}
	{
		// GMRS: call sign only, no QSO logging or bands. FRS: anonymous.
		auto qso_hidden = [](MainWindow &w) {
			for (auto *g : w.findChildren<QGroupBox *>())
				if (g->title().startsWith("QSO"))
					return g->isHidden();
			return false;
		};
		auto station_text = [](MainWindow &w) {
			for (auto *l : w.findChildren<QLabel *>())
				if (l->text().startsWith("My call:"))
					return l->text();
			return QString();
		};
		// A ham grid square is stored but GMRS and FRS don't use or show it.
		QSettings().setValue("service", "gmrs");
		QSettings().setValue("gmrsCallSign", "N0CALL");
		QSettings().setValue("adif/myGrid", "FN31pr");
		{
			MainWindow gmrs;
			QPushButton *send = button_starting_with(&gmrs, "Transmit");
			CHECK(send && send->isEnabled(), "GMRS with a call sign locked");
			CHECK(qso_hidden(gmrs), "QSO box shown for GMRS");
			CHECK(station_text(gmrs) == "My call: N0CALL", "GMRS station: '%s'", qPrintable(station_text(gmrs)));
		}
		QSettings().setValue("service", "frs");
		{
			MainWindow frs;
			QPushButton *send = button_starting_with(&frs, "Transmit");
			CHECK(send && send->isEnabled(), "FRS without a call sign locked");
			CHECK(qso_hidden(frs), "QSO box shown for FRS");
			CHECK(station_text(frs) == "My call: ANONYMOUS", "FRS station: '%s'", qPrintable(station_text(frs)));
		}
		QSettings().setValue("service", "ham");
		QSettings().setValue("callSign", "N0CALL");
		QSettings().remove("gmrsCallSign");
		QSettings().setValue("adif/myGrid", "FN31pr");
		CHECK(!qso_hidden(window), "QSO box hidden for ham");
	}
	{
		// Service dropdown in the main window; channels for FRS and GMRS.
		QComboBox *service = nullptr, *channel = nullptr, *band = nullptr;
		for (auto *c : window.findChildren<QComboBox *>()) {
			if (c->findText("FRS") >= 0 && c->findText("GMRS") >= 0)
				service = c;
			else if (c->findData(QString("2m")) >= 0)
				band = c;
			else if (c->itemText(0) == "Not set")
				channel = c; // only "Not set" while the service is ham
		}
		CHECK(service && channel && band, "service/channel/band dropdowns missing");
		if (service && channel && band) {
			CHECK(!band->isHidden() && channel->isHidden(), "ham shows channels or hides bands");
			service->setCurrentIndex(service->findText("GMRS"));
			CHECK(QSettings().value("service").toString() == "gmrs", "service not saved from the main window");
			QPushButton *f1 = button_starting_with(&window, "F1");
			CHECK(f1 && f1->text().contains("Calling"), "GMRS macros not loaded: '%s'", f1 ? qPrintable(f1->text()) : "");
			CHECK(band->isHidden() && !channel->isHidden(), "GMRS shows bands or hides channels");
			CHECK(channel->count() == 31, "GMRS channels: %d", channel->count());
			channel->setCurrentIndex(channel->findData(QString("20R")));
			CHECK(QSettings().value("adif/gmrsChannel").toString() == "20R", "channel not saved");
			CHECK(channel->itemData(channel->currentIndex(), Qt::ToolTipRole).toString().contains("transmit 467.6750"),
				"repeater tip: %s", qPrintable(channel->itemData(channel->currentIndex(), Qt::ToolTipRole).toString()));
			service->setCurrentIndex(service->findText("FRS"));
			CHECK(channel->count() == 23 && channel->currentIndex() == 0, "FRS channels: %d, current %d",
				channel->count(), channel->currentIndex());
			CHECK(QSettings().value("adif/gmrsChannel").toString() == "20R", "GMRS channel lost on FRS");
			channel->setCurrentIndex(channel->findData(QString("3")));
			CHECK(QSettings().value("adif/frsChannel").toString() == "3", "FRS channel not saved");
			// Each service keeps its own channel.
			service->setCurrentIndex(service->findText("GMRS"));
			CHECK(channel->currentData().toString() == "20R", "GMRS channel not restored: '%s'",
				qPrintable(channel->currentData().toString()));
			service->setCurrentIndex(service->findText("FRS"));
			CHECK(channel->currentData().toString() == "3", "FRS channel not restored");
			service->setCurrentIndex(service->findText("Amateur radio (ham)"));
			CHECK(!band->isHidden() && channel->isHidden() && !qso_hidden_main(window), "back to ham");
			f1 = button_starting_with(&window, "F1");
			CHECK(f1 && f1->text().contains("CQ"), "ham macros not back: '%s'", f1 ? qPrintable(f1->text()) : "");
		}
	}

	{
		QLabel *indicator = nullptr;
		for (auto *l : window.findChildren<QLabel *>())
			if (l->text() == "RX")
				indicator = l;
		CHECK(indicator && indicator->toolTip().startsWith("RX: listening"), "RX indicator has no tip: '%s'",
			indicator ? qPrintable(indicator->toolTip()) : "none");
	}
	if (other) {
		// Call signs are upper case as they are typed, with the cursor kept.
		other->clear();
		other->setFocus();
		for (QChar c : QString("dl1abc")) {
			QKeyEvent press(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier, QString(c));
			QApplication::sendEvent(other, &press);
		}
		CHECK(other->text() == "DL1ABC" && other->cursorPosition() == 6, "typed call sign not upper case: '%s' at %d",
			qPrintable(other->text()), other->cursorPosition());
		other->setCursorPosition(3);
		QKeyEvent press(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier, "x");
		QApplication::sendEvent(other, &press);
		CHECK(other->text() == "DL1XABC" && other->cursorPosition() == 4, "insert in the middle: '%s' at %d",
			qPrintable(other->text()), other->cursorPosition());
	}
	if (tx && other) {
		other->setText("DL1ABC");
		QPushButton *answer = button_starting_with(&window, "F2");
		CHECK(answer && answer->text().contains("Answer"), "F2 not labelled Answer");
		if (answer)
			answer->click();
		CHECK(tx->toPlainText() == "DL1ABC de N0CALL ", "F2 inserted '%s'", qPrintable(tx->toPlainText()));
		tx->insertPlainText(std::string(200, 'x').c_str());
		QLabel *budget = nullptr;
		for (auto *l : window.findChildren<QLabel *>())
			if (l->text().contains("sent as"))
				budget = l;
		// 217 bytes: breaks after "N0CALL", then the 200 byte word is split hard.
		CHECK(budget && budget->text().contains("sent as 3 messages"), "long text budget wrong: '%s'",
			budget ? qPrintable(budget->text()) : "none");
		tx->setPlainText("DL1ABC de N0CALL: rig is a laptop speaker, antenna is a mic");
	}

	// Appearance preference. Offscreen ignores color scheme requests, which
	// also exercises the Fusion fallback used on such platforms.
	{
		auto dark_ui = [] { return QApplication::palette().color(QPalette::Window).lightness() < 128; };
		bool system_dark = dark_ui();
		apply_appearance(Appearance::Dark);
		CHECK(dark_ui(), "dark mode not applied");
		apply_appearance(Appearance::Light);
		CHECK(!dark_ui(), "light mode not applied");
		apply_appearance(Appearance::System);
		CHECK(dark_ui() == system_dark, "system appearance not restored");
		Settings st = Settings::load();
		st.appearance = Appearance::Dark;
		st.save();
		CHECK(Settings::load().appearance == Appearance::Dark, "appearance not saved");
		st.appearance = Appearance::System;
		st.save();
	}

	// Band and preset dropdowns (US plan by default).
	{
		QComboBox *band = nullptr, *preset = nullptr;
		for (auto *c : window.findChildren<QComboBox *>()) {
			if (c->findData(QString("1.25m")) >= 0)
				band = c;
			else if (c->itemText(0) == "No band" || c->itemText(0) == "Frequency")
				preset = c;
		}
		CHECK(band && preset, "band/preset dropdowns missing");
		if (band && preset) {
			CHECK(band->findData(QString("4m")) < 0, "4m offered under the US plan");
			CHECK(!preset->isEnabled(), "presets enabled without a band");
			band->setCurrentIndex(band->findData(QString("2m")));
			CHECK(preset->isEnabled(), "presets disabled for 2m");
			QStringList items;
			for (int i = 0; i < preset->count(); ++i)
				if (!preset->itemText(i).isEmpty())
					items << preset->itemText(i);
			CHECK(items.contains("145.510 FM") && items.contains("145.700 USB") && items.size() == 11,
				"2m presets: %s", qPrintable(items.join(" | ")));
			preset->setCurrentIndex(preset->findText("145.530 FM"));
			CHECK(std::fabs(QSettings().value("adif/radioFrequency").toDouble() - 145.53) < 1e-9, "preset not saved");
			CHECK(QSettings().value("adif/band").toString() == "2m", "band not saved");
			band->setCurrentIndex(band->findData(QString("70cm")));
			CHECK(QSettings().value("adif/radioFrequency").toDouble() == 0, "2m frequency kept after switching to 70cm");
			CHECK(preset->findText("446.050 FM") >= 0, "70cm presets missing");
			band->setCurrentIndex(band->findData(QString("2m")));
			preset->setCurrentIndex(preset->findText("145.700 USB"));
		}
	}

	// QSO logging.
	{
		QLineEdit *date = nullptr, *start = nullptr, *end = nullptr, *rst_sent = nullptr, *rst_rcvd = nullptr, *grid = nullptr;
		date = window.findChild<QLineEdit *>("qsoDate");
		start = window.findChild<QLineEdit *>("qsoStart");
		end = window.findChild<QLineEdit *>("qsoEnd");
		for (auto *e : window.findChildren<QLineEdit *>()) {
			if (e->toolTip().startsWith("Signal report you sent"))
				rst_sent = e;
			else if (e->toolTip().startsWith("Signal report you received"))
				rst_rcvd = e;
			else if (e->toolTip().startsWith("Their Maidenhead"))
				grid = e;
		}
		CHECK(rst_sent && rst_rcvd && grid, "RST/grid fields missing");
		QPushButton *log_button = button_starting_with(&window, "Log QSO");
		CHECK(date && start && end && log_button && other, "QSO fields missing");
		if (date && start && end && log_button && other) {
			auto read_log = [] {
				QFile f("app_test_log.adif");
				return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()) : QString();
			};
			other->clear();
			date->setText("2026-11-27");
			start->setText("23:58:30");
			end->setText("00:03:10");
			log_button->click();
			CHECK(read_log().isEmpty(), "logged without a call sign");
			CHECK(date->text() == "2026-11-27", "fields cleared after a failed log");

			other->setText("DL1ABC");
			if (rst_sent && rst_rcvd && grid) {
				rst_sent->setText("59");
				rst_rcvd->setText("-12");
				grid->setText("jo6");
				log_button->click();
				CHECK(read_log().isEmpty() && grid->hasFocus() == grid->isActiveWindow(), "3-character grid accepted");
				grid->setText("jo62QM");
			}
			log_button->click();
			QString adi = read_log();
			CHECK(adi.contains("<GRIDSQUARE:6>JO62qm <RST_SENT:2>59 <RST_RCVD:3>-12"), "rst/grid: %s", qPrintable(adi));
			CHECK(rst_sent && rst_sent->text().isEmpty() && rst_rcvd->text().isEmpty() && grid->text().isEmpty(),
				"RST/grid not cleared");
			CHECK(adi.contains("<CALL:6>DL1ABC <QSO_DATE:8>20261127 <TIME_ON:6>235830 "
				"<QSO_DATE_OFF:8>20261128 <TIME_OFF:6>000310 <MODE:4>OFDM"), "QSO record: %s", qPrintable(adi));
			CHECK(adi.contains("<BAND:2>2m") && adi.contains("<FREQ:5>145.7"), "band/freq missing: %s", qPrintable(adi));
			CHECK(adi.contains("<STATION_CALLSIGN:6>N0CALL"), "station call missing");
			CHECK(other->text().isEmpty() && date->text().isEmpty() && start->text().isEmpty() && end->text().isEmpty(),
				"fields not cleared: '%s' '%s' '%s' '%s'", qPrintable(other->text()), qPrintable(date->text()),
				qPrintable(start->text()), qPrintable(end->text()));
			CHECK(rx && rx->toPlainText().contains("QSO logged, 2026-11-27 23:58-00:03 UTC"), "no confirmation in receive pane");

			// Bad time is refused and nothing more is written.
			other->setText("G4XYZ");
			date->setText("2026-11-28");
			start->setText("25:00:00");
			log_button->click();
			CHECK(!read_log().contains("G4XYZ") && other->text() == "G4XYZ", "invalid time accepted");
			other->setText("DL1ABC");
			QFile::remove("app_test_log.adif");
			QFile::remove("chattergram-messages.txt");
		}
	}

	// Optionally also save the settings dialog for each radio service, as
	// <prefix>-ham.png, <prefix>-gmrs.png and <prefix>-frs.png.
	if (argc > 2) {
		for (auto [service, name] : {std::pair{RadioService::Ham, "ham"}, {RadioService::GMRS, "gmrs"},
				 {RadioService::FRS, "frs"}}) {
			Settings st = Settings::load();
			st.service = service;
			if (service == RadioService::GMRS)
				st.set_call_sign("WRXX123");
			SettingsDialog dialog(st, {"Default"}, {"Default"}, "test");
			dialog.resize(560, 760);
			dialog.show();
			QApplication::processEvents();
			QString path = QString::fromLocal8Bit(argv[2]) + '-' + name + ".png";
			CHECK(dialog.grab().save(path), "cannot save %s", qPrintable(path));
		}
		// And the main window for GMRS and FRS, as <prefix>-main-gmrs.png etc.
		QComboBox *service = nullptr, *channel = nullptr;
		for (auto *c : window.findChildren<QComboBox *>()) {
			if (c->findText("FRS") >= 0)
				service = c;
			else if (c->itemText(0) == "Not set" && c->findData(QString("2m")) < 0)
				channel = c;
		}
		if (service && channel) {
			for (auto [name, ch] : {std::pair{"GMRS", "20R"}, {"FRS", "3"}}) {
				service->setCurrentIndex(service->findText(name));
				channel->setCurrentIndex(channel->findData(QString(ch)));
				QApplication::processEvents();
				QString path = QString::fromLocal8Bit(argv[2]) + "-main-" + QString(name).toLower() + ".png";
				CHECK(window.grab().save(path), "cannot save %s", qPrintable(path));
			}
			service->setCurrentIndex(service->findText("Amateur radio (ham)"));
		}
	}

	if (argc > 1) {
		QTimer::singleShot(300, [&] {
			QPixmap shot = window.grab();
			CHECK(shot.save(QString::fromLocal8Bit(argv[1])), "cannot save screenshot");
			app.quit();
		});
		app.exec();
	}

	QSettings().clear();
	std::printf("%d/%d checks passed\n", checks - failures, checks);
	return failures ? 1 : 0;
}
