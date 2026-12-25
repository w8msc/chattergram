/*
Tests for the desktop app: macro expansion, settings, and a smoke test
of the main window rendered offscreen.

Uses its own QSettings domain so the real app's settings are never touched.
Optionally pass a path to save a screenshot of the main window.
*/

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QComboBox>
#include <QFontMetrics>
#include <QGroupBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextEdit>
#include <QTimeZone>
#include <QThread>
#include <QTimer>

#include <cmath>
#include <cstdio>
#include <utility>

#include <fcntl.h>
#include <unistd.h>

#include "appearance.hh"
#include "gps_source.hh"
#include "serial_gps.hh"
#include "macro_dialog.hh"
#include "macros.hh"
#include "rx_view.hh"
#include "rx_view.hh"
#include "keep_awake.hh"
#include "main_window.hh"
#include "modem_worker.hh"
#include "notice_dialog.hh"
#include "operator_notice.hh"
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

	r = expand_macro("73 <CALL><reset_qso><RESET_QSOX>", ctx);
	CHECK(r.reset_qso && !r.clear && r.text == "73 DL1ABC<RESET_QSOX>", "RESET_QSO: '%s'", qPrintable(r.text));

	// Every time is UTC, even from a local clock (UTC+5 here).
	MacroContext east = ctx;
	east.now = QDateTime(QDate(2026, 11, 28), QTime(2, 5), QTimeZone(5 * 3600));
	r = expand_macro("<TIME> <DATE> <UTC> <UDATE>", east);
	CHECK(r.text == "21:05 2026-11-27 21:05Z 2026-11-27", "times not UTC: '%s'", qPrintable(r.text));

	r = expand_macro("QTH <MYGRID>, <mygrid4>; <MYGRID5>", ctx);
	CHECK(r.text == "QTH FN31pr, FN31; <MYGRID5>", "grid tags: '%s'", qPrintable(r.text));
	ctx.my_grid.clear();
	r = expand_macro("grid <MYGRID4>", ctx);
	CHECK(r.text == "grid " && r.missing == QStringList{"MYGRID4"}, "missing grid not reported");

	ctx.their_call.clear();
	r = expand_macro("<CALL> de <MYCALL>", ctx);
	CHECK(r.text == " de N0CALL" && r.missing == QStringList{"CALL"}, "missing CALL not reported");

	// <GPS>: the current GGA sentence, or reported missing without a fix.
	const QString gga = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47";
	ctx.gps = gga;
	r = expand_macro("QTH <gps> de <MYCALL>", ctx);
	CHECK(r.text == "QTH " + gga + " de N0CALL" && r.missing.isEmpty(), "GPS: '%s'", qPrintable(r.text));
	ctx.gps.clear();
	r = expand_macro("QTH <GPS>", ctx);
	CHECK(r.text == "QTH " && r.missing == QStringList{"GPS"}, "missing GPS not reported");
	CHECK(uses_gps_tag("pos <gps> k") && uses_gps_tag("<GPS>") && !uses_gps_tag("GPS <GPSX>") && !uses_gps_tag(""),
		"uses_gps_tag");
	bool listed = false;
	for (const auto &t : macro_tags())
		listed |= QString(t.tag) == "<GPS>";
	CHECK(listed, "<GPS> not in the tag list");

	auto d = default_macros();
	CHECK(d.size() == kMacroCount && !d[0].empty() && d[kMacroCount - 1].empty(), "defaults wrong");
}

// Columns line up in the macro editor: fixed-width text, and nothing in
// front of its first line.
void test_macro_dialog() {
	const QString grid = "     0 1 2\n20 |   ! \" |\n60 | ` i W |";
	MacroDialog dialog(9, Macro{"Grid", grid + "<TX>"}, MacroContext{});
	auto *text = dialog.findChild<QPlainTextEdit *>();
	auto *preview = dialog.findChild<QLabel *>("macroPreview");
	CHECK(text && preview, "macro text or preview missing");
	if (!text || !preview)
		return;
	CHECK(preview->text() == grid, "preview: '%s'", qPrintable(preview->text()));
	for (const QWidget *w : {static_cast<QWidget *>(text), static_cast<QWidget *>(preview)}) {
		const QFontMetrics fm(w->font());
		CHECK(fm.horizontalAdvance("iiii") == fm.horizontalAdvance("WWWW"), "%s font isn't fixed-width",
			w->metaObject()->className());
	}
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
	ping.call = "W1AW";
	ping.info = "Received a ping from W1AW";
	CHECK(message_log_line(ping) == "2026-11-27 21:30:05Z  W1AW  Received a ping from W1AW\n", "info line '%s'",
		qPrintable(message_log_line(ping)));
	ping.call.clear();
	CHECK(message_log_line(ping).startsWith("2026-11-27 21:30:05Z  -  "), "line without a call '%s'",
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

void test_gps() {
	Settings a;
	CHECK(a.gps.port.isEmpty() && a.gps.baud == kGpsDefaultBaud, "GPS defaults");
	a.gps.port = " /dev/ttyUSB0 ";
	a.gps.baud = 1234;
	a.sanitize();
	CHECK(a.gps.port == "/dev/ttyUSB0" && a.gps.baud == kGpsDefaultBaud, "GPS sanitize: '%s' %d",
		qPrintable(a.gps.port), a.gps.baud);
	a.gps.baud = 4800;
	a.save();
	CHECK(Settings::load().gps == a.gps, "GPS settings round trip");
	QSettings().remove("gps");

	// A receiver on a pseudo-terminal, as if plugged into USB: read only
	// while wanted.
	int master = posix_openpt(O_RDWR | O_NOCTTY);
	if (master < 0 || grantpt(master) != 0 || unlockpt(master) != 0) {
		std::printf("no pseudo-terminal, skipping the GPS source check\n");
		return;
	}
	GpsSettings g;
	g.port = ptsname(master);
	GpsSource source;
	source.configure(g);
	CHECK(source.currentGga().isEmpty() && source.status() == "GPS is off", "GPS read while not wanted");
	source.setWanted(true);
	const std::string fix = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47\r\n";
	CHECK(::write(master, fix.data(), fix.size()) == ssize_t(fix.size()), "write to pty");
	for (int i = 0; i < 200 && source.currentGga().isEmpty(); ++i)
		QThread::msleep(10);
	CHECK(source.currentGga() + "\r\n" == QString::fromStdString(fix) && source.status().isEmpty(),
		"GPS source: '%s' (%s)", qPrintable(source.currentGga()), qPrintable(source.status()));
	source.setWanted(false);
	CHECK(source.currentGga().isEmpty(), "GPS still read after stop");

	// A port that does not exist says so.
	g.port = "/dev/chattergram-no-such-gps";
	source.configure(g);
	source.setWanted(true);
	CHECK(source.currentGga().isEmpty() && source.status().contains("cannot open"), "status '%s'",
		qPrintable(source.status()));
	::close(master);

	// GPS has its own page in Settings, apart from PTT.
	SettingsDialog dialog(Settings::load(), {"Default"}, {"Default"}, "test");
	QStringList pages;
	for (auto *tabs : dialog.findChildren<QTabWidget *>())
		for (int i = 0; i < tabs->count(); ++i)
			pages << tabs->tabText(i);
	CHECK(pages.contains("PTT") && pages.contains("GPS"), "Settings pages: %s", qPrintable(pages.join(", ")));
}

void test_us_band_plan_only() {
	// Only frequencies open to US amateurs for now.
	QSettings().setValue("adif/bandPlan", "IARU_R1");
	CHECK(Settings::load().band_plan == BandPlan::US, "Region 1 band plan loaded");
	QSettings().remove("adif/bandPlan");
	SettingsDialog dialog(Settings::load(), {"Default"}, {"Default"}, "test");
	QComboBox *plan = nullptr;
	for (auto *c : dialog.findChildren<QComboBox *>())
		if (c->findData(static_cast<int>(BandPlan::IARU_R1)) >= 0)
			plan = c;
	CHECK(plan, "band plan dropdown missing");
	if (!plan)
		return;
	auto *model = qobject_cast<QStandardItemModel *>(plan->model());
	int r1 = plan->findData(static_cast<int>(BandPlan::IARU_R1));
	CHECK(model && !model->item(r1)->isEnabled(), "Region 1 can be chosen");
	CHECK(plan->currentData().toInt() == static_cast<int>(BandPlan::US), "US plan not selected");
	CHECK(dialog.settings().band_plan == BandPlan::US, "dialog returns another plan");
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

	Settings alert;
	CHECK(alert.call_alert, "call-sign ding off by default");
	CHECK(alert.alert_goes_to_radio(), "both on the system default: the ding would reach the radio");
	alert.output.device = "USB Audio CODEC";
	CHECK(!alert.alert_goes_to_radio(), "radio on USB, ding on the default output");
	alert.alert_device = "USB Audio CODEC";
	CHECK(alert.alert_goes_to_radio(), "ding on the radio's device");

}

void test_station_required() {
	Settings a;
	CHECK(a.call_sign.isEmpty() && a.my_grid.isEmpty(), "station not blank by default");
	CHECK(!a.station_complete() && a.station_missing() == QStringList{"call sign"}, "blank station can transmit");
	a.call_sign = "n0call";
	a.sanitize();
	// The grid square is optional.
	CHECK(a.call_sign == "N0CALL" && a.station_complete(), "missing: %s",
		qPrintable(a.station_missing().join(", ")));
	a.my_grid = "FN";
	a.sanitize();
	CHECK(!a.station_complete() && a.station_missing() == QStringList{"grid square"},
		"2 character grid accepted for transmitting");
	a.my_grid = "fn31PR";
	a.sanitize();
	CHECK(a.station_complete() && a.my_grid == "FN31pr", "complete station locked: '%s'", qPrintable(a.my_grid));
	a.save();
	Settings b = Settings::load();
	CHECK(b.call_sign == "N0CALL" && b.my_grid == "FN31pr" && b.station_complete(), "station not saved");
	// The placeholder of earlier builds is not a call sign.
	QSettings().setValue("callSign", "ANONYMOUS");
	CHECK(Settings::load().call_sign.isEmpty(), "ANONYMOUS kept as call sign");
	QSettings().remove("callSign");
	QSettings().remove("adif/myGrid");
}

// Answers the next modal dialog with Accept (true) or Decline (false).
void answer_notice(bool accept) {
	QTimer::singleShot(0, [accept] {
		auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
		CHECK(dialog, "no notice dialog shown");
		if (dialog)
			accept ? dialog->accept() : dialog->reject();
	});
}

void test_operator_notice() {
	QSettings().remove("noticeAccepted");
	CHECK(accepted_notice_version() == 0, "notice accepted before it was shown");
	QString html = operator_notice_html();
	CHECK(html.count("<li>") == int(operator_notice().points.size()), "notice points: %s", qPrintable(html));

	// Declining quits and is not remembered.
	answer_notice(false);
	CHECK(!confirm_operator_notice(), "declined notice let the app start");
	CHECK(accepted_notice_version() == 0, "declined notice saved as accepted");

	answer_notice(true);
	CHECK(confirm_operator_notice(), "accepted notice kept the app closed");
	CHECK(accepted_notice_version() == kOperatorNoticeVersion, "acceptance not saved");
	// Once accepted, no dialog: this would hang if one were shown.
	CHECK(confirm_operator_notice(), "accepted notice asked again");
	// Saving settings must not reset it.
	Settings::load().save();
	CHECK(accepted_notice_version() == kOperatorNoticeVersion, "settings save reset the acceptance");

	// An older accepted version asks again.
	set_accepted_notice_version(kOperatorNoticeVersion - 1);
	answer_notice(false);
	CHECK(!confirm_operator_notice(), "changed notice not shown again");

	NoticeDialog confirm(NoticeDialog::Mode::Confirm), review(NoticeDialog::Mode::Review);
	CHECK(confirm.findChildren<QPushButton *>().size() == 2, "confirm needs Accept and Decline");
	CHECK(review.findChildren<QPushButton *>().size() == 1, "review needs only Close");
	QSettings().remove("noticeAccepted");
}

void test_keep_awake() {
	CHECK(Settings().keep_awake, "keep awake not on by default");
	Settings s = Settings::load();
	s.keep_awake = false;
	s.save();
	CHECK(!Settings::load().keep_awake, "keep awake not saved");
	QSettings().remove("keepAwake");
	CHECK(Settings::load().keep_awake, "keep awake not on when unset");
#ifdef __APPLE__
	KeepAwake k;
	CHECK(k.set(true) && k.active(), "no sleep assertion on macOS");
	CHECK(k.set(true) && k.active(), "second set(true) failed");
	CHECK(k.set(false) && !k.active(), "sleep assertion not released");
#endif
}

void test_missing_devices() {
	const QString missing = "ChatterGram test: no such device";
	ModemWorker worker;
	QStringList missing_inputs, errors;
	int listening = 0, done = 0;
	QObject::connect(&worker, &ModemWorker::inputMissing, [&](const QString &d) { missing_inputs << d; });
	QObject::connect(&worker, &ModemWorker::listening, [&] { ++listening; });
	QObject::connect(&worker, &ModemWorker::error, [&](const QString &e) { errors << e; });
	QObject::connect(&worker, &ModemWorker::transmitting, [&](bool on) { done += !on; });
	worker.start();
	AudioSettings in;
	in.device = missing;
	worker.configureInput(in);
	CHECK(missing_inputs == QStringList{missing} && listening == 0, "missing input: %s",
		qPrintable(missing_inputs.join(", ")));
	// Never silently switched to the computer's own microphone.
	AudioSettings out;
	out.device = missing;
	worker.configureOutput(out);
	worker.transmit("hello", "N0CALL", EncoderSettings{});
	CHECK(done == 1 && errors.size() == 1 && errors.first().contains("not connected"), "transmit: %s",
		qPrintable(errors.join(", ")));
	worker.shutdown();
}

// The time, call and info sit beside the messages, not between them.
void test_message_pane() {
	RxView view;
	view.resize(800, 300);
	view.show();
	LogEntry e;
	e.time = QDateTime::currentDateTimeUtc();
	e.kind = LogEntry::Kind::Received;
	e.call = "DL1ABC";
	e.info = "Received";
	e.text = "  /\\_/\\\n ( o.o )";
	view.append(e);
	e.call = "K1ABC";
	e.text = "  > ^ <";
	view.append(e);
	e.info = "Received a ping from W1AW";
	e.text.clear();
	view.append(e);
	QApplication::processEvents();
	if (qEnvironmentVariableIsSet("PANE_SHOT"))
		view.grab().save(qEnvironmentVariable("PANE_SHOT"));
	CHECK(view.toPlainText() == "  /\\_/\\\n ( o.o )\n  > ^ <\nReceived a ping from W1AW", "pane text: '%s'",
		qPrintable(view.toPlainText()));

	auto *info = view.findChild<QWidget *>("messageInfo");
	CHECK(info && info->width() > 100 && info->geometry().right() < view.viewport()->geometry().left() + 1,
		"info column not left of the messages");
	if (!info)
		return;
	// Clicking down the column finds each message's call once, in order.
	QStringList clicked;
	QObject::connect(&view, &RxView::callClicked, [&](const QString &call) { clicked.append(call); });
	QFont small = view.font();
	small.setPointSizeF(small.pointSizeF() * 0.85);
	const int call_x = 20 + QFontMetrics(small).horizontalAdvance("00:00:00Z");
	auto calls = [&] {
		QStringList found;
		int last_row = -1;
		for (int y = 0; y < info->height(); ++y) {
			clicked.clear();
			QMouseEvent release(QEvent::MouseButtonRelease, QPointF(call_x, y), info->mapToGlobal(QPointF(call_x, y)),
				Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
			QApplication::sendEvent(info, &release);
			if (clicked.isEmpty())
				continue;
			// Lines may touch, so tell them apart by the message's line.
			int row = view.cursorForPosition(QPoint(0, y)).blockNumber();
			if (row != last_row)
				found.append(clicked.first());
			last_row = row;
		}
		return found.join(' ');
	};
	CHECK(calls() == "DL1ABC K1ABC K1ABC", "calls in the column: '%s'", qPrintable(calls()));

	// Each part of a split text has its own info, and so do received messages
	// that follow closely, with no gap between the messages.
	auto line_step = [&](int block) {
		QTextDocument *d = view.document();
		return view.cursorRect(QTextCursor(d->findBlockByNumber(block + 1))).top() -
			view.cursorRect(QTextCursor(d->findBlockByNumber(block))).top();
	};
	view.clearAll();
	e.kind = LogEntry::Kind::Sent;
	e.call = "W1AW";
	e.parts = 3;
	for (e.part = 1; e.part <= 3; ++e.part) {
		e.text = QString("art %1").arg(e.part);
		view.append(e);
	}
	e.kind = LogEntry::Kind::Received;
	e.part = e.parts = 1;
	e.info = "Received";
	e.call = "DL1ABC";
	e.text = "one";
	view.append(e);
	e.time = e.time.addSecs(4);
	e.text = "two";
	view.append(e);
	e.time = e.time.addSecs(60);
	e.text = "later";
	view.append(e);
	QApplication::processEvents();
	CHECK(calls() == "W1AW W1AW W1AW DL1ABC DL1ABC DL1ABC", "calls after split messages: '%s'", qPrintable(calls()));
	const int row = QFontMetrics(view.font()).lineSpacing();
	for (int i = 0; i < 5; ++i)
		CHECK(line_step(i) <= row + 1, "gap after message %d: %d, line %d", i, line_step(i), row);

	// Past the limit the oldest go and the column still matches the text.
	for (int i = 0; i < kMaxLogEntries; ++i) {
		e.call = "W1TEST";
		e.time = e.time.addSecs(60);
		e.text = QString("message %1").arg(i);
		view.append(e);
	}
	QApplication::processEvents();
	CHECK(view.verticalScrollBar()->value() == view.verticalScrollBar()->maximum(), "pane not at the newest message");
	CHECK(calls().endsWith("W1TEST"), "newest message's call not found: '%s'", qPrintable(calls()));
	view.clearAll();
	CHECK(view.toPlainText().isEmpty() && info->width() == 0, "pane not cleared");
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
	test_macro_dialog();
	test_message_log();
	test_ptt_settings();
	test_gps();
	test_station_required();
	test_operator_notice();
	test_keep_awake();
	test_missing_devices();
	test_message_pane();
	test_qso_time_entry();
	test_us_band_plan_only();

	CHECK(call_sign_from_text("dl1abc") == "DL1ABC", "plain");
	CHECK(call_sign_from_text("  DL1ABC: ") == "DL1ABC", "punctuation: '%s'", qPrintable(call_sign_from_text("  DL1ABC: ")));
	CHECK(call_sign_from_text("(N0CALL),") == "N0CALL", "brackets");
	CHECK(call_sign_from_text("DL1ABC de N0CALL").isEmpty(), "multiple words accepted");
	CHECK(call_sign_from_text("TOOLONGCALL").isEmpty(), "10 chars accepted");
	CHECK(call_sign_from_text("dl1abc/p,") == "DL1ABC/P", "portable call: '%s'", qPrintable(call_sign_from_text("dl1abc/p,")));
	CHECK(call_sign_from_text("DL1ABC//P").isEmpty(), "empty part accepted");
	CHECK(call_sign_from_text("Łódź").isEmpty(), "non-ASCII accepted");
	CHECK(call_sign_from_text("").isEmpty(), "empty accepted");
	CHECK(call_sign_from_text("59").isEmpty() && call_sign_from_text("73!").isEmpty(), "bare number accepted as call");

	CHECK(grid_from_text("jo62QM,") == "JO62qm", "grid: '%s'", qPrintable(grid_from_text("jo62QM,")));
	CHECK(grid_from_text("(FN31)") == "FN31" && grid_from_text("FN31pr42") == "FN31pr42", "grid variants");
	CHECK(grid_from_text("JO6").isEmpty() && grid_from_text("ZZ99").isEmpty() && grid_from_text("hello").isEmpty(),
		"invalid grid accepted");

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
		// The grid square is optional: without one transmitting works.
		QSettings().remove("adif/myGrid");
		{
			MainWindow no_grid;
			QPushButton *send = button_starting_with(&no_grid, "Transmit");
			CHECK(send && send->isEnabled(), "Transmit locked without the optional grid square");
		}
		// Without a call sign it stays locked. The window is gone before the
		// event loop runs, so its startup prompt never shows.
		QSettings().remove("callSign");
		MainWindow locked;
		QPushButton *send = button_starting_with(&locked, "Transmit");
		QPushButton *ping = button_starting_with(&locked, "Ping");
		CHECK(send && !send->isEnabled() && ping && !ping->isEnabled(), "Transmit not locked without a call sign");
		bool label = false;
		for (auto *l : locked.findChildren<QLabel *>())
			label |= l->text().startsWith("Transmit locked");
		CHECK(label, "no locked notice in the station bar");
		QSettings().setValue("adif/myGrid", "FN31pr");
		QSettings().setValue("callSign", "N0CALL");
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
			else if (c->findText("Manual Frequency") >= 0)
				preset = c;
		}
		CHECK(band && preset, "band/preset dropdowns missing");
		if (band && preset) {
			CHECK(band->findData(QString("4m")) < 0, "4m offered under the US plan");
			CHECK(preset->count() == 1 && preset->currentIndex() == -1, "presets offered without a band");
			band->setCurrentIndex(band->findData(QString("2m")));
			QStringList items;
			for (int i = 0; i < preset->count(); ++i)
				if (!preset->itemText(i).isEmpty())
					items << preset->itemText(i);
			CHECK(items.contains("145.510 FM") && items.contains("145.700 USB") && items.last() == "Manual Frequency" && items.size() == 11,
				"2m presets: %s", qPrintable(items.join(" | ")));
			CHECK(preset->currentIndex() == -1 && preset->placeholderText() == "Frequency" && preset->findText("Frequency") < 0,
				"\"Frequency\" is an entry, or something is selected before choosing");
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
		QLineEdit *date = nullptr, *start = nullptr, *end = nullptr, *comment = nullptr, *grid = nullptr;
		date = window.findChild<QLineEdit *>("qsoDate");
		start = window.findChild<QLineEdit *>("qsoStart");
		end = window.findChild<QLineEdit *>("qsoEnd");
		comment = window.findChild<QLineEdit *>("qsoComment");
		for (auto *e : window.findChildren<QLineEdit *>())
			if (e->toolTip().startsWith("Their Maidenhead"))
				grid = e;
		CHECK(comment && grid, "comment/grid fields missing");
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
			if (comment && grid) {
				comment->setText(" ChatterGram via 2m FM ");
				grid->setText("jo6");
				log_button->click();
				CHECK(read_log().isEmpty() && grid->hasFocus() == grid->isActiveWindow(), "3-character grid accepted");
				grid->setText("jo62QM");
			}
			log_button->click();
			QString adi = read_log();
			CHECK(adi.contains("<GRIDSQUARE:6>JO62qm") && adi.contains("<COMMENT:21>ChatterGram via 2m FM"),
				"comment/grid: %s", qPrintable(adi));
			CHECK(!adi.contains("<RST_"), "signal report written: %s", qPrintable(adi));
			CHECK(comment && comment->text().isEmpty() && grid && grid->text().isEmpty(), "comment/grid not cleared");
			// The QSO ends when Log QSO is clicked, whatever End held.
			QString today = QDateTime::currentDateTimeUtc().date().toString("yyyyMMdd");
			CHECK(adi.contains("<CALL:6>DL1ABC <QSO_DATE:8>20261127 <TIME_ON:6>235830 "
				"<QSO_DATE_OFF:8>" + today + " <TIME_OFF:6>") && !adi.contains("000310"),
				"QSO record: %s", qPrintable(adi));
			CHECK(adi.contains("<MODE:4>OFDM"), "mode missing: %s", qPrintable(adi));
			CHECK(adi.contains("<BAND:2>2m") && adi.contains("<FREQ:5>145.7"), "band/freq missing: %s", qPrintable(adi));
			CHECK(adi.contains("<STATION_CALLSIGN:6>N0CALL"), "station call missing");
			CHECK(other->text().isEmpty() && date->text().isEmpty() && start->text().isEmpty() && end->text().isEmpty(),
				"fields not cleared: '%s' '%s' '%s' '%s'", qPrintable(other->text()), qPrintable(date->text()),
				qPrintable(start->text()), qPrintable(end->text()));
			CHECK(rx && rx->toPlainText().contains("QSO logged, 2026-11-27 23:58-"), "no confirmation in receive pane");

			// No date or times at all: the QSO is logged as starting and
			// ending now, and without a grid square (always optional).
			other->setText("K1ABC");
			log_button->click();
			adi = read_log();
			CHECK(adi.contains("<CALL:5>K1ABC <QSO_DATE:8>" + today) && other->text().isEmpty(),
				"QSO without times not logged: %s", qPrintable(adi));
			CHECK(adi.count("<GRIDSQUARE:") == 1, "grid written without one entered: %s", qPrintable(adi));
			CHECK(adi.count("<COMMENT:") == 1, "comment written without one entered: %s", qPrintable(adi));

			// A typed frequency is logged with the band it lies in, also one
			// without presets, and stays for the next QSO.
			auto *freq = window.findChild<QLineEdit *>("qsoFreq");
			CHECK(freq && freq->text() == "145.700", "preset not shown in the QSO row: '%s'",
				freq ? qPrintable(freq->text()) : "no field");
			// It is locked until Manual Frequency is chosen among the presets.
			QComboBox *presets = nullptr;
			for (auto *c : window.findChildren<QComboBox *>())
				if (c->findText("Manual Frequency") >= 0)
					presets = c;
			CHECK(presets, "no Manual Frequency choice");
			if (freq && presets) {
				CHECK(!freq->isEnabled(), "frequency unlocked with a preset chosen");
				presets->setCurrentIndex(presets->findText("Manual Frequency"));
				CHECK(freq->isEnabled() && freq->text() == "145.700", "Manual Frequency didn't unlock the field");
				presets->setCurrentIndex(presets->findText("145.530 FM"));
				CHECK(!freq->isEnabled() && freq->text() == "145.530", "a preset didn't lock the field again");
				presets->setCurrentIndex(presets->findText("Manual Frequency"));
				other->setText("W1AW");
				freq->setText("14,0705");
				log_button->click();
				adi = read_log();
				CHECK(adi.contains("<FREQ:7>14.0705 <BAND:3>20m"), "typed frequency: %s", qPrintable(adi));
				CHECK(freq->text() == "14.0705", "frequency not kept: '%s'", qPrintable(freq->text()));
				CHECK(freq->isEnabled() && presets->currentText() == "Manual Frequency", "locked after logging");
				other->setText("W2XYZ");
				freq->setText("99.5");
				log_button->click();
				CHECK(!read_log().contains("W2XYZ") && other->text() == "W2XYZ", "99.5 MHz accepted");
				CHECK(QSettings().value("adif/band").toString() == "20m", "band changed by a refused frequency");
				freq->setText("146.52");
				log_button->click();
				CHECK(read_log().contains("<FREQ:6>146.52 <BAND:2>2m"), "back to 2m: %s", qPrintable(read_log()));
				const auto logged = read_log().count("<FREQ:");
				other->setText("W3ABC");
				freq->clear();
				log_button->click();
				CHECK(read_log().contains("W3ABC") && read_log().count("<FREQ:") == logged, "blank frequency logged");
			}

			// Bad time is refused and nothing more is written.
			other->setText("G4XYZ");
			date->setText("2026-11-28");
			start->setText("25:00:00");
			log_button->click();
			CHECK(!read_log().contains("G4XYZ") && other->text() == "G4XYZ", "invalid time accepted");
			// Clicking a caller's call starts the QSO now, in UTC; the same
			// caller again keeps that start.
			auto *rx_view = window.findChild<RxView *>();
			CHECK(rx_view, "receive view missing");
			if (rx_view) {
				other->clear();
				date->clear();
				start->clear();
				emit rx_view->callClicked("W1TEST");
				QDateTime now = QDateTime::currentDateTimeUtc();
				CHECK(other->text() == "W1TEST" && date->text() == now.date().toString("yyyy-MM-dd")
					&& std::abs(QTime::fromString(start->text(), "HH:mm:ss").secsTo(now.time())) < 5,
					"caller didn't start the QSO: %s %s", qPrintable(date->text()), qPrintable(start->text()));
				start->setText("12:00:00");
				emit rx_view->callClicked("W1TEST");
				CHECK(start->text() == "12:00:00", "same caller restarted the QSO");
				emit rx_view->callClicked("K1ABC");
				CHECK(other->text() == "K1ABC" && start->text() != "12:00:00", "new caller kept the old start");
			}
			other->setText("DL1ABC");
			QFile::remove("app_test_log.adif");
			QFile::remove("chattergram-messages.txt");
		}
	}

	// Optionally also save the settings dialog as a second screenshot.
	if (argc > 2) {
		SettingsDialog dialog(Settings::load(), {"Default"}, {"Default"}, "test");
		dialog.resize(560, 760);
		dialog.show();
		QApplication::processEvents();
		CHECK(dialog.grab().save(QString::fromLocal8Bit(argv[2])), "cannot save %s", argv[2]);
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
