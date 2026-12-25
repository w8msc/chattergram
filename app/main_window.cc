/*
Main window: receive pane, transmit pane, macro buttons and waterfall
*/

#include "main_window.hh"

#include "chattergram_version.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QKeyEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
#include <QPermissions>
#endif
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QSettings>
#include <QSplitter>
#include <QStatusBar>
#include <QTimeZone>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <ctime>

#include "adif.hh"
#include "band_plans.hh"
#include "call_alert.hh"
#include "demo.hh"

#include "appearance.hh"
#include "macro_dialog.hh"
#include "notice_dialog.hh"
#include "rx_view.hh"
#include "settings_dialog.hh"
#include "spectrum_view.hh"

namespace chattergram {

namespace {

// Temporary status messages revert to the persistent one after this long,
// like on Android.
constexpr int kStatusTimeoutMs = 10000;

// Pause between queued transmissions. The worker already ignores the input
// for a second after each one, so this mostly gives the far end time to
// finish decoding.
constexpr int kQueueGapMs = 750;

// Value of the Manual Frequency entry among the presets (in MHz).
constexpr double kManualFrequency = -1;

QString describe(const QString &shortcut_text, const QKeySequence &key) {
	return QStringLiteral("%1 (%2)").arg(shortcut_text, key.toString(QKeySequence::NativeText));
}

// MHz with at least 3 decimals, more when needed: "145.530", "14.0705".
QString format_mhz(double mhz) {
	QString f = QString::number(mhz, 'f', 6);
	while (f.endsWith('0') && f.size() - f.indexOf('.') > 4)
		f.chop(1);
	return f;
}

}

QString normalize_qso_date(const QString &text) {
	QString digits = text;
	digits.remove(QRegularExpression("[^0-9]"));
	if (digits.size() != 8)
		return text.trimmed();
	return digits.left(4) + '-' + digits.mid(4, 2) + '-' + digits.mid(6, 2);
}

QString normalize_qso_time(const QString &text) {
	QString digits = text;
	digits.remove(QRegularExpression("[^0-9]"));
	if (digits.size() == 4)
		digits += "00";
	if (digits.size() != 6)
		return text.trimmed();
	return digits.left(2) + ':' + digits.mid(2, 2) + ':' + digits.mid(4, 2);
}

MainWindow::MainWindow(QWidget *parent)
	: QMainWindow(parent), settings(Settings::load()), macros(load_macros()) {
	gps = new GpsSource(this);
	gps->configure(settings.gps);
	forget_saved_log();
	apply_appearance(settings.appearance);
	setWindowTitle(QApplication::applicationDisplayName());

	auto *central = new QWidget(this);
	auto *layout = new QVBoxLayout(central);
	layout->setContentsMargins(8, 6, 8, 0);
	layout->setSpacing(6);

	// Station bar: station, band and frequency.
	auto *station = new QHBoxLayout;
	my_call = new QLabel(central);
	station->addWidget(my_call);
	station->addSpacing(16);
	station->addWidget(new QLabel(tr("Band:"), central));
	band_combo = new QComboBox(central);
	band_combo->setFocusPolicy(Qt::ClickFocus);
	band_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	connect(band_combo, &QComboBox::currentIndexChanged, this, [this] {
		if (updating_combos)
			return;
		settings.band = band_combo->currentData().toString();
		// A frequency from another band can't be logged; drop it.
		if (adif_band(settings.radio_freq_mhz) != settings.band.toStdString())
			settings.radio_freq_mhz = 0;
		settings.save();
		rebuildPresetCombo();
	});
	station->addWidget(band_combo);
	preset_combo = new QComboBox(central);
	preset_combo->setFocusPolicy(Qt::ClickFocus);
	// Room for the longest label, "Manual Frequency".
	preset_combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	preset_combo->setMinimumContentsLength(16);
	// The whole list without scrolling, Manual Frequency at the end included.
	preset_combo->setMaxVisibleItems(20);
	connect(preset_combo, &QComboBox::currentIndexChanged, this, [this] {
		if (updating_combos)
			return;
		QVariant v = preset_combo->currentData();
		if (!v.isValid())
			return;
		manual_frequency = v.toDouble() == kManualFrequency;
		if (manual_frequency) {
			// Unlock the field, starting from the frequency in use.
			showFrequency();
			qso_freq->setFocus();
			qso_freq->selectAll();
			setStatus(tr("Type the frequency in the MHz box"), true);
			return;
		}
		settings.radio_freq_mhz = v.toDouble();
		settings.save();
		showFrequency();
		if (settings.radio_freq_mhz > 0)
			setStatus(tr("Set your radio to %1 MHz %2").arg(preset_combo->currentText().section(' ', 0, 0),
				preset_combo->currentText().section(' ', 1)), true);
	});
	station->addWidget(preset_combo);
	station->addStretch(1);
	tx_indicator = new QLabel(central);
	tx_indicator->setAlignment(Qt::AlignCenter);
	tx_indicator->setMinimumWidth(110);
	station->addWidget(tx_indicator);
	layout->addLayout(station);
	layout->addWidget(createQsoBar(central));

	splitter = new QSplitter(Qt::Vertical, central);
	splitter->setChildrenCollapsible(false);
	// Messages pane: label, the conversation, and Clear Messages under it.
	auto *rx_pane = new QWidget(splitter);
	auto *rx_layout = new QVBoxLayout(rx_pane);
	rx_layout->setContentsMargins(0, 0, 0, 0);
	rx_layout->setSpacing(2);
	rx_layout->addWidget(sectionLabel(tr("Messages"), rx_pane));
	rx = new RxView(rx_pane);
	rx_layout->addWidget(rx, 1);
	auto *clear_row = new QHBoxLayout;
	clear_row->addStretch(1);
	auto *clear_rx = new QPushButton(tr("Clear Messages"), rx_pane);
	clear_rx->setAutoDefault(false);
	clear_rx->setFocusPolicy(Qt::NoFocus);
	clear_rx->setToolTip(tr("Clear the sent and received messages above (the log files are kept)"));
	connect(clear_rx, &QPushButton::clicked, this, &MainWindow::clearMessages);
	clear_row->addWidget(clear_rx);
	rx_layout->addLayout(clear_row);
	connect(rx, &RxView::callClicked, this, &MainWindow::setOtherStation);
	// The QSO fields don't exist yet here; they are created right after.
	connect(rx, &RxView::gridSelected, this, [this](const QString &found) {
		QString grid = found.left(6); // the field holds up to 6, e.g. FN31pr
		qso_grid->setText(grid);
		setStatus(tr("Their grid: %1").arg(grid), true);
	});
	connect(rx, &RxView::copyToTransmit, this, [this](const QString &text) {
		tx->moveCursor(QTextCursor::End);
		tx->insertPlainText(text);
		tx->setFocus();
	});
	// Waterfall on top (as on the phone), then messages, then transmit.
	spectrum = new SpectrumView(splitter);
	splitter->addWidget(spectrum);
	splitter->addWidget(rx_pane);
	splitter->addWidget(createTransmitPane());
	// Extra height goes to the messages, not the waterfall.
	splitter->setStretchFactor(0, 0);
	splitter->setStretchFactor(1, 3);
	splitter->setStretchFactor(2, 1);
	layout->addWidget(splitter, 1);
	setCentralWidget(central);

	status = new QLabel(this);
	status->setTextInteractionFlags(Qt::TextSelectableByMouse);
	statusBar()->addWidget(status, 1);
	status_timer = new QTimer(this);
	status_timer->setSingleShot(true);
	connect(status_timer, &QTimer::timeout, this, [this] { status->setText(persistent_status); });
	gap_timer = new QTimer(this);
	gap_timer->setSingleShot(true);
	connect(gap_timer, &QTimer::timeout, this, &MainWindow::sendNext);

	createMenus();
	rebuildBandCombo();
	updateMacroButtons();
	updateTxIndicator();
	updateTransmitLock();
	if (!settings.station_complete()) {
		// Ask right away, once the main window is up.
		QTimer::singleShot(0, this, [this] {
			QMessageBox::information(this, tr("Call Sign Required"),
				tr("Enter your call sign before transmitting; the grid square is optional. "
				   "They are saved and only need to be entered once."));
			openSettings();
		});
	}

	worker = new ModemWorker;
	worker->moveToThread(&worker_thread);
	connect(&worker_thread, &QThread::finished, worker, &QObject::deleteLater);
	connect(&worker_thread, &QThread::started, worker, &ModemWorker::start);
	connect(this, &MainWindow::configureInput, worker, &ModemWorker::configureInput);
	connect(this, &MainWindow::configureOutput, worker, &ModemWorker::configureOutput);
	connect(this, &MainWindow::configurePtt, worker, &ModemWorker::configurePtt);
	connect(this, &MainWindow::transmit, worker, &ModemWorker::transmit);
	connect(this, &MainWindow::abortTransmission, worker, &ModemWorker::abortTransmission);
	connect(this, &MainWindow::setSpectrumEnabled, worker, &ModemWorker::setSpectrumEnabled);
	connect(this, &MainWindow::refreshDevices, worker, &ModemWorker::refreshDevices);
	connect(worker, &ModemWorker::spectrum, spectrum, &SpectrumView::setImages);
	connect(worker, &ModemWorker::inputLevel, spectrum, &SpectrumView::setLevel);
	connect(this, &MainWindow::setRecording, worker, &ModemWorker::setRecording);
	connect(worker, &ModemWorker::event, this, &MainWindow::onEvent);
	connect(worker, &ModemWorker::transmitting, this, &MainWindow::onTransmitting);
	connect(worker, &ModemWorker::listening, this, [this] {
		missing_input.clear();
		updateTxIndicator();
		setStatus(tr("Listening"));
	});
	connect(worker, &ModemWorker::inputMissing, this, [this](const QString &device) {
		missing_input = device;
		updateTxIndicator();
		setStatus(tr("Audio input \"%1\" is not connected; waiting for it").arg(device));
	});
	connect(worker, &ModemWorker::error, this, [this](const QString &msg) { setStatus(msg); });
	connect(worker, &ModemWorker::notice, this, [this](const QString &msg) { setStatus(msg, true); });
	connect(worker, &ModemWorker::devices, this, [this](const QStringList &in, const QStringList &out, const QString &be) {
		input_devices = in;
		output_devices = out;
		backend = be;
	});
	connect(spectrum, &SpectrumView::visibilityChanged, this, [this](bool visible) {
		emit setSpectrumEnabled(visible, spectrum->tint());
	});
	worker_thread.setObjectName("modem");
	worker_thread.start(QThread::HighPriority);

	emit configureOutput(settings.output);
	emit configurePtt(settings.ptt);
	applyRecording();
	startAudio();
	keep_awake.set(settings.keep_awake);

	QSettings s;
	if (!restoreGeometry(s.value("window/geometry").toByteArray()))
		resize(820, 760);
	// Pane sizes are saved by position; those from before the waterfall moved
	// to the top ("window/splitter") would size the wrong panes, and those of
	// 0.1.20-dev ("window/panes") gave the waterfall a spectrum curve's room.
	s.remove("window/splitter");
	s.remove("window/panes");
	splitter->restoreState(s.value("window/layout").toByteArray());
	tx->setFocus();
}

MainWindow::~MainWindow() {
	QMetaObject::invokeMethod(worker, &ModemWorker::shutdown, Qt::BlockingQueuedConnection);
	worker_thread.quit();
	worker_thread.wait();
}

QLabel *MainWindow::sectionLabel(const QString &text, QWidget *parent) {
	auto *label = new QLabel(text, parent);
	QFont f = label->font();
	f.setBold(true);
	label->setFont(f);
	return label;
}

QWidget *MainWindow::createTransmitPane() {
	auto *pane = new QWidget(splitter);
	auto *v = new QVBoxLayout(pane);
	v->setContentsMargins(0, 0, 0, 0);
	v->setSpacing(4);

	v->addWidget(sectionLabel(tr("Transmit"), pane));
	tx = new QPlainTextEdit(pane);
	tx->setPlaceholderText(tr("Type here, then Transmit. Text longer than 170 bytes is sent as several messages."));
	tx->setTabChangesFocus(true);
	QFont f = rx->font();
	tx->setFont(f);
	tx->setMinimumHeight(60);
	tx->installEventFilter(this);
	connect(tx, &QPlainTextEdit::textChanged, this, &MainWindow::updateBudget);
	v->addWidget(tx, 1);

	auto *row = new QHBoxLayout;
	budget = new QLabel(pane);
	row->addWidget(budget, 1);
	auto *clear = new QPushButton(tr("Clear"), pane);
	clear->setToolTip(tr("Clear the transmit pane"));
	connect(clear, &QPushButton::clicked, tx, &QPlainTextEdit::clear);
	row->addWidget(clear);
	auto *ping = ping_button = new QPushButton(tr("Ping"), pane);
	ping->setToolTip(describe(tr("Transmit just your call sign"), QKeySequence(Qt::CTRL | Qt::Key_P)));
	connect(ping, &QPushButton::clicked, this, &MainWindow::queuePing);
	row->addWidget(ping);
	auto *stop = new QPushButton(tr("Stop"), pane);
	stop->setToolTip(describe(tr("Stop transmitting and drop the queue"), QKeySequence(Qt::Key_Escape)));
	connect(stop, &QPushButton::clicked, this, &MainWindow::stopAll);
	row->addWidget(stop);
	auto *send = send_button = new QPushButton(tr("Transmit"), pane);
	send->setDefault(true);
	send->setToolTip(describe(tr("Transmit the transmit pane"), QKeySequence(Qt::CTRL | Qt::Key_Return)));
	connect(send, &QPushButton::clicked, this, &MainWindow::transmitPane);
	row->addWidget(send);
	v->addLayout(row);

	v->addWidget(createMacroBar());
	updateBudget();
	return pane;
}

QWidget *MainWindow::createMacroBar() {
	auto *bar = new QWidget(splitter);
	auto *grid = new QGridLayout(bar);
	grid->setContentsMargins(0, 2, 0, 4);
	grid->setSpacing(4);
	constexpr int kPerRow = kMacroCount / 2;
	for (int i = 0; i < kMacroCount; ++i) {
		auto *b = new QPushButton(bar);
		b->setAutoDefault(false);
		b->setFocusPolicy(Qt::NoFocus);
		b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		b->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(b, &QPushButton::clicked, this, [this, i] { runMacro(i); });
		connect(b, &QPushButton::customContextMenuRequested, this, [this, i, b](const QPoint &pos) {
			QMenu menu;
			menu.addAction(tr("Edit Macro F%1…").arg(i + 1), this, [this, i] { editMacro(i); });
			menu.exec(b->mapToGlobal(pos));
		});
		grid->addWidget(b, i / kPerRow, i % kPerRow);
		macro_buttons.append(b);
	}
	return bar;
}

void MainWindow::createMenus() {
	QMenu *file = menuBar()->addMenu(tr("&File"));
	QAction *prefs = file->addAction(tr("&Settings…"), this, &MainWindow::openSettings);
	prefs->setMenuRole(QAction::PreferencesRole);
	prefs->setShortcut(QKeySequence::Preferences);
	QAction *log_qso = file->addAction(tr("&Log QSO"), this, &MainWindow::logQso);
	log_qso->setShortcut(Qt::CTRL | Qt::Key_L);
	file->addAction(tr("Show ADIF &Log File"), this, [this] {
		QFileInfo info(settings.adifPath());
		QDir().mkpath(info.absolutePath());
		QDesktopServices::openUrl(QUrl::fromLocalFile(info.absolutePath()));
		setStatus(tr("ADIF log: %1%2").arg(QDir::toNativeSeparators(info.absoluteFilePath()),
			info.exists() ? QString() : tr(" (created with the first message)")), true);
	});
	file->addAction(tr("Show &Message Log File"), this, [this] {
		QFileInfo info(settings.messageLogPath());
		QDir().mkpath(info.absolutePath());
		QDesktopServices::openUrl(QUrl::fromLocalFile(info.absolutePath()));
		setStatus(tr("Message log: %1%2").arg(QDir::toNativeSeparators(info.absoluteFilePath()),
			info.exists() ? QString() : tr(" (created with the first message)")), true);
	});
	file->addSeparator();
	QAction *quit = file->addAction(tr("&Quit"), this, &QWidget::close);
	quit->setMenuRole(QAction::QuitRole);
	quit->setShortcut(QKeySequence::Quit);

	QMenu *txm = menuBar()->addMenu(tr("&Transmit"));
	QAction *send = send_action = txm->addAction(tr("&Transmit"), this, &MainWindow::transmitPane);
	send->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Return), QKeySequence(Qt::CTRL | Qt::Key_Enter)});
	QAction *ping = ping_action = txm->addAction(tr("Send &Ping"), this, &MainWindow::queuePing);
	ping->setShortcut(Qt::CTRL | Qt::Key_P);
	QAction *stop = txm->addAction(tr("&Stop and Drop Queue"), this, &MainWindow::stopAll);
	stop->setShortcut(Qt::Key_Escape);
	txm->addSeparator();
	QAction *clear_tx = txm->addAction(tr("&Clear Transmit Pane"), tx, &QPlainTextEdit::clear);
	clear_tx->setShortcut(Qt::CTRL | Qt::Key_K);

	QMenu *mac = menuBar()->addMenu(tr("&Macros"));
	for (int i = 0; i < kMacroCount; ++i) {
		QAction *a = mac->addAction(QString(), this, [this, i] { runMacro(i); });
		a->setShortcut(QKeySequence(Qt::Key_F1 + i));
		// Keep F-keys working while typing in the transmit pane.
		a->setShortcutContext(Qt::WindowShortcut);
		macro_actions.append(a);
	}
	mac->addSeparator();
	edit_macro_menu = mac->addMenu(tr("&Edit Macro"));
	for (int i = 0; i < kMacroCount; ++i)
		edit_macro_menu->addAction(QString(), this, [this, i] { editMacro(i); });
	mac->addAction(tr("&Restore Default Macros…"), this, [this] {
		if (QMessageBox::question(this, tr("Restore Default Macros"),
				tr("Replace all macros with the defaults?")) != QMessageBox::Yes)
			return;
		macros = default_macros();
		save_macros(macros);
		updateMacroButtons();
	});

	// The waterfall is always shown (no View → Waterfall); drop the old
	// choice so nothing else picks it up.
	QSettings().remove("window/waterfall");
	QMenu *view = menuBar()->addMenu(tr("&View"));
	view->addAction(tr("Clear &Messages…"), this, &MainWindow::clearMessages);

	QMenu *help = menuBar()->addMenu(tr("&Help"));
	help->addAction(tr("Operator &Responsibility…"), this, [this] {
		NoticeDialog(NoticeDialog::Mode::Review, this).exec();
	});
	// Keep both About items in Help on every platform (issue #10). NoRole,
	// not the default text heuristic, stops macOS moving them to the app menu.
	QAction *about_action = help->addAction(tr("&About ChatterGram"), this, &MainWindow::about);
	about_action->setMenuRole(QAction::NoRole);
	QAction *about_qt = help->addAction(tr("About &Qt"), qApp, &QApplication::aboutQt);
	about_qt->setMenuRole(QAction::NoRole);
}

void MainWindow::updateMacroButtons() {
	// The GPS runs only while some macro uses <GPS>.
	bool want_gps = false;
	for (const Macro &m : macros)
		want_gps |= uses_gps_tag(m.text);
	gps->setWanted(want_gps);
	for (int i = 0; i < kMacroCount; ++i) {
		const Macro &m = macros[i];
		QString label = m.label.isEmpty() ? (m.empty() ? QString() : m.text.left(10)) : m.label;
		QString key = QStringLiteral("F%1").arg(i + 1);
		QPushButton *b = macro_buttons[i];
		b->setText(label.isEmpty() ? key : QStringLiteral("%1  %2").arg(key, label));
		b->setToolTip(m.empty() ? tr("Empty – click to program. Right-click to edit.")
			: tr("%1\n\nRight-click to edit.").arg(m.text));
		QFont f = b->font();
		f.setItalic(m.empty());
		b->setFont(f);
		macro_actions[i]->setText(m.empty() ? tr("F%1 (empty)").arg(i + 1) : (label.isEmpty() ? key : label));
		edit_macro_menu->actions()[i]->setText(tr("F%1 %2…").arg(i + 1).arg(label));
	}
}

MacroContext MainWindow::macroContext() const {
	MacroContext ctx;
	ctx.my_call = settings.call_sign;
	ctx.my_grid = settings.my_grid;
	ctx.their_call = other_call->text().trimmed();
	ctx.last_message = last_message;
	ctx.gps = gps->currentGga();
	return ctx;
}

void MainWindow::runMacro(int index) {
	const Macro &m = macros[index];
	if (m.empty()) {
		editMacro(index);
		return;
	}
	MacroResult r = expand_macro(m.text, macroContext());
	if (!r.missing.isEmpty()) {
		QString why = tr("Macro F%1: nothing to insert for %2").arg(index + 1).arg(r.missing.join(", "));
		// Say why there is no position: no fix yet, no permission, ...
		if (r.missing.contains("GPS") && !gps->status().isEmpty())
			why += tr(" (%1)").arg(gps->status());
		setStatus(why, true);
	}
	if (r.clear)
		tx->clear();
	// After expanding, so <CALL> in the same macro still has the old call.
	if (r.reset_qso)
		clearQso();
	if (!r.text.isEmpty()) {
		tx->moveCursor(QTextCursor::End);
		tx->insertPlainText(r.text);
	}
	if (r.ping)
		queuePing();
	if (r.transmit)
		transmitPane();
	tx->setFocus();
}

void MainWindow::editMacro(int index) {
	MacroDialog dialog(index, macros[index], macroContext(), this);
	if (dialog.exec() != QDialog::Accepted)
		return;
	macros[index] = dialog.macro();
	save_macros(macros);
	updateMacroButtons();
}

void MainWindow::rebuildBandCombo() {
	updating_combos = true;
	band_combo->clear();
	band_combo->addItem(tr("Not set"), QString());
	for (const BandPresets &b : band_plan(settings.band_plan)) {
		QString name = QString::fromStdString(b.band);
		band_combo->addItem(name, name);
	}
	// A typed frequency can be in a band without presets, e.g. 20m.
	if (!settings.band.isEmpty() && band_combo->findData(settings.band) < 0)
		band_combo->addItem(settings.band, settings.band);
	int i = band_combo->findData(settings.band);
	band_combo->setCurrentIndex(i < 0 ? 0 : i);
	band_combo->setToolTip(tr("Band in use (%1 band plan), written to the BAND field of the ADIF log.")
		.arg(QString::fromLatin1(band_plan_name(settings.band_plan))));
	updating_combos = false;
	rebuildPresetCombo();
}

void MainWindow::rebuildPresetCombo() {
	updating_combos = true;
	preset_combo->clear();
	const BandPresets *b = band_presets(settings.band_plan, settings.band.toStdString());
	// Shown while nothing is selected; not an entry of the list.
	preset_combo->setPlaceholderText(b ? tr("Frequency") : settings.band.isEmpty() ? tr("No band") : tr("No presets"));
	int current = -1;
	if (b) {
		auto add = [&](const std::vector<FrequencyPreset> &list, const QString &mode) {
			if (preset_combo->count() > 0)
				preset_combo->insertSeparator(preset_combo->count());
			for (const FrequencyPreset &p : list) {
				preset_combo->addItem(tr("%1 %2").arg(format_mhz(p.mhz), mode), p.mhz);
				if (std::fabs(p.mhz - settings.radio_freq_mhz) < 1e-6)
					current = preset_combo->count() - 1;
			}
		};
		add(b->fm, tr("FM"));
		add(b->usb, tr("USB"));
		preset_combo->setToolTip(tr("Presets in MHz from the %1 band plan: %2.\n"
			"FM: tune to the channel. USB: set the dial here; the signal sits 0.7-2.3 kHz above it.\n"
			"Manual Frequency: type any other in the QSO row.\n"
			"The selection is logged as FREQ in the ADIF log. Check local band plans and coordination.")
			.arg(QString::fromLatin1(band_plan_name(settings.band_plan)), QString::fromStdString(b->segment)));
	} else {
		preset_combo->setToolTip(settings.band.isEmpty() ? tr("Choose a band to see frequency presets, or Manual Frequency to type one.")
			: tr("There are no presets for %1; choose Manual Frequency to type one.").arg(settings.band));
	}
	// Last, under the presets.
	if (b)
		preset_combo->insertSeparator(preset_combo->count());
	preset_combo->addItem(tr("Manual Frequency"), kManualFrequency);
	const int manual = preset_combo->count() - 1;
	// A frequency that isn't a preset was typed (QSO row or Settings).
	if (current < 0 && settings.radio_freq_mhz > 0)
		manual_frequency = true;
	preset_combo->setCurrentIndex(manual_frequency ? manual : current);
	updating_combos = false;
	showFrequency();
}

void MainWindow::showFrequency() {
	qso_freq->setText(settings.radio_freq_mhz > 0 ? format_mhz(settings.radio_freq_mhz) : QString());
	qso_freq->setEnabled(manual_frequency);
}

bool MainWindow::useTypedFrequency() {
	const QString text = qso_freq->text().trimmed().replace(',', '.');
	double mhz = 0;
	// Blank: no FREQ in the log, and the band stays as chosen.
	QString band = settings.band;
	if (!text.isEmpty()) {
		mhz = text.toDouble();
		band = QString::fromStdString(adif_band(mhz));
		if (band.isEmpty())
			return false;
	}
	if (std::fabs(mhz - settings.radio_freq_mhz) > 1e-7 || band != settings.band) {
		settings.radio_freq_mhz = mhz;
		settings.band = band;
		settings.save();
		rebuildBandCombo();
	} else {
		showFrequency();
	}
	return true;
}

void MainWindow::updateBudget() {
	QString text = tx->toPlainText();
	QByteArray bytes = text.toUtf8();
	int n = static_cast<int>(bytes.size());
	if (n == 0) {
		budget->setText(tr("%1 bytes per message").arg(kPayloadMax));
		return;
	}
	if (n <= kPayloadMax) {
		// The three operation modes trade capacity for protection.
		QString level = n <= 85 ? tr("strong") : n <= 128 ? tr("medium") : tr("normal");
		budget->setText(tr("%1 / %2 bytes, %3 protection").arg(n).arg(kPayloadMax).arg(level));
		return;
	}
	size_t parts = split_payload(std::string_view(bytes.constData(), bytes.size())).size();
	budget->setText(tr("%1 bytes, sent as %2 messages").arg(n).arg(parts));
}

void MainWindow::transmitPane() {
	QString text = tx->toPlainText();
	if (text.trimmed().isEmpty() || !canTransmit())
		return;
	queueText(text, settings.call_sign, tr("Transmitted"));
	tx->clear();
}

void MainWindow::queueText(const QString &text, const QString &call, const QString &info) {
	QByteArray bytes = text.toUtf8();
	auto parts = split_payload(std::string_view(bytes.constData(), bytes.size()));
	for (size_t i = 0; i < parts.size(); ++i) {
		QString label = parts.size() == 1 ? info : tr("%1 (%2/%3)").arg(info).arg(i + 1).arg(parts.size());
		queue.append({QByteArray::fromStdString(parts[i]), call, label, int(i) + 1, int(parts.size())});
	}
	if (!is_transmitting && !gap_timer->isActive())
		sendNext();
	updateTxIndicator();
}

void MainWindow::queuePing() {
	if (!canTransmit())
		return;
	queue.append({QByteArray(), settings.call_sign, tr("Sent ping")});
	if (!is_transmitting && !gap_timer->isActive())
		sendNext();
	updateTxIndicator();
}

void MainWindow::sendNext() {
	if (is_transmitting || queue.isEmpty())
		return;
	if (!settings.station_complete()) {
		queue.clear();
		updateTxIndicator();
		return;
	}
	Outgoing o = queue.takeFirst();
	log(LogEntry::Kind::Sent, o.call, o.info, QString::fromUtf8(o.payload), o.part, o.parts);
	// Calling CQ starts a new contact: forget the last station's call.
	if (o.call == settings.call_sign && is_cq_call(std::string_view(o.payload.data(), o.payload.size())))
		other_call->clear();
	// Log our own messages (not pings) against the other station.
	QString their = other_call->text().trimmed();
	if (!o.payload.isEmpty() && o.call == settings.call_sign && !their.isEmpty())
		touchQso();
	if (settings.adif_log_messages && settings.adif_log_sent && !o.payload.isEmpty() && o.call == settings.call_sign && !their.isEmpty())
		logAdif(their, tr("TX: %1").arg(QString::fromUtf8(o.payload)));
	emit transmit(o.payload, o.call, settings.encoder());
	// Set immediately so a second click can't race the worker's confirmation.
	is_transmitting = true;
	updateTxIndicator();
}

void MainWindow::updateTransmitLock() {
	bool ok = settings.station_complete();
	for (QPushButton *b : {send_button, ping_button})
		b->setEnabled(ok);
	for (QAction *a : {send_action, ping_action})
		a->setEnabled(ok);
	QString locked = tr("Set your %1 in Settings to transmit").arg(settings.station_missing().join(tr(" and ")));
	send_button->setToolTip(ok ? describe(tr("Transmit the transmit pane"), QKeySequence(Qt::CTRL | Qt::Key_Return)) : locked);
	ping_button->setToolTip(ok ? describe(tr("Transmit just your call sign"), QKeySequence(Qt::CTRL | Qt::Key_P)) : locked);
	if (ok) {
		my_call->setText(tr("My call: %1  Grid: %2").arg(settings.call_sign, settings.my_grid));
		my_call->setStyleSheet(QString());
		my_call->setToolTip(QString());
	} else {
		my_call->setText(tr("Transmit locked: set %1").arg(settings.station_missing().join(tr(" and "))));
		my_call->setStyleSheet(QStringLiteral("QLabel { color: #c62828; font-weight: bold; }"));
		my_call->setToolTip(locked);
	}
}

bool MainWindow::canTransmit() {
	if (settings.station_complete())
		return true;
	setStatus(tr("Transmit locked: set your %1 in Settings").arg(settings.station_missing().join(tr(" and "))), true);
	return false;
}

void MainWindow::stopAll() {
	bool had = !queue.isEmpty();
	queue.clear();
	gap_timer->stop();
	if (is_transmitting)
		emit abortTransmission();
	else if (had)
		setStatus(tr("Queue dropped"), true);
	updateTxIndicator();
}

void MainWindow::onTransmitting(bool active) {
	is_transmitting = active;
	if (active)
		setStatus(tr("Transmitting"));
	else if (!queue.isEmpty())
		gap_timer->start(kQueueGapMs);
	updateTxIndicator();
}

void MainWindow::updateTxIndicator() {
	bool busy = is_transmitting || gap_timer->isActive();
	bool no_input = !busy && !missing_input.isEmpty();
	QString text = busy ? tr("TX") : no_input ? tr("NO INPUT") : tr("RX");
	if (!queue.isEmpty())
		text += tr("  +%1 queued").arg(queue.size());
	tx_indicator->setText(text);
	// It only shows the state; the tip says what it means and how to stop.
	QString tip = is_transmitting ? tr("TX: transmitting now. Receiving is paused until it ends.")
		: busy ? tr("TX: pausing between queued messages.")
		: no_input ? tr("NO INPUT: the audio input \"%1\" is not connected. ChatterGram starts listening "
			"again as soon as it is back; it never switches to another microphone.").arg(missing_input)
		: tr("RX: listening and decoding messages from the audio input.");
	if (!queue.isEmpty())
		tip += ' ' + (queue.size() == 1 ? tr("1 message waiting to be sent.")
			: tr("%1 messages waiting to be sent.").arg(queue.size()));
	if (busy || !queue.isEmpty())
		tip += ' ' + tr("Stop (Esc) ends the transmission and drops the queue.");
	tip += "\n\n" + tr("Green RX: receiving. Red TX: transmitting.");
	tx_indicator->setToolTip(tip);
	QColor bg = busy ? QColor(0xc6, 0x28, 0x28) : no_input ? QColor(0x75, 0x75, 0x75) : QColor(0x2e, 0x7d, 0x32);
	tx_indicator->setStyleSheet(QStringLiteral("QLabel { background: %1; color: white; border-radius: 4px; "
		"padding: 2px 10px; font-weight: bold; }").arg(bg.name()));
}

void MainWindow::startAudio() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
	// On macOS this shows the system prompt the first time; elsewhere it is
	// granted immediately. Before Qt 6.5 there is no permission API; macOS
	// then prompts when the input device is first opened.
	QMicrophonePermission mic;
	switch (qApp->checkPermission(mic)) {
		case Qt::PermissionStatus::Undetermined:
			setStatus(tr("Waiting for microphone access…"));
			qApp->requestPermission(mic, this, [this] { startAudio(); });
			return;
		case Qt::PermissionStatus::Denied:
			setStatus(tr("Microphone access denied. Allow it in System Settings → Privacy & Security → Microphone."));
			return;
		case Qt::PermissionStatus::Granted:
			break;
	}
#endif
	emit configureInput(settings.input);
}

void MainWindow::applySettings(const Settings &next) {
	bool input_changed = next.input != settings.input;
	bool output_changed = next.output != settings.output;
	bool ptt_changed = next.ptt != settings.ptt;
	bool look_changed = next.appearance != settings.appearance;
	bool awake_changed = next.keep_awake != settings.keep_awake;
	QString band = settings.band;
	settings = next;
	alert_skip_noted = false;
	// The band lives in the main window, not the dialog.
	settings.band = band;
	settings.sanitize();
	settings.save();
	updateTransmitLock();
	rebuildBandCombo();
	if (look_changed)
		apply_appearance(settings.appearance);
	if (output_changed)
		emit configureOutput(settings.output);
	if (ptt_changed)
		emit configurePtt(settings.ptt);
	gps->configure(settings.gps);
	applyRecording();
	if (input_changed)
		startAudio();
	if (!keep_awake.set(settings.keep_awake) && awake_changed)
		setStatus(tr("Cannot keep the computer awake on this system"), true);
}

void MainWindow::applyRecording() {
	bool on = settings.debug_mode && settings.recording != Recording::Off;
	emit setRecording(on ? Settings::recordings_dir() : QString(), int(settings.recording),
		settings.recording_limits.max_files, settings.recording_limits.max_megabytes);
}

void MainWindow::setStatus(const QString &text, bool temporary) {
	if (temporary) {
		status_timer->start(kStatusTimeoutMs);
	} else {
		status_timer->stop();
		persistent_status = text;
	}
	status->setText(text);
}

void MainWindow::log(LogEntry::Kind kind, const QString &call, const QString &info, const QString &text,
		int part, int parts) {
	LogEntry e;
	e.time = QDateTime::currentDateTimeUtc();
	e.kind = kind;
	e.call = call;
	e.info = info;
	e.text = text;
	e.part = part;
	e.parts = parts;
	entries.append(e);
	while (entries.size() > kMaxLogEntries)
		entries.removeFirst();
	rx->append(e);
	QString err;
	if (!append_message_log(settings.messageLogPath(), e, err))
		setStatus(tr("Message log: %1").arg(err), true);
}

void MainWindow::logAdif(const QString &their_call, const QString &comment) {
	if (!settings.adif_log_messages || their_call.isEmpty())
		return;
	AdifRecord r;
	r.call = their_call.toStdString();
	r.station_callsign = settings.call_sign.toStdString();
	r.time = std::time(nullptr);
	r.band = settings.band.toStdString();
	r.freq_mhz = settings.radio_freq_mhz;
	r.my_gridsquare = settings.my_grid.toStdString();
	r.comment = comment.toStdString();
	std::string err;
	if (!adif_append(QFile::encodeName(settings.adifPath()).toStdString(), r, CHATTERGRAM_VERSION, err))
		setStatus(tr("ADIF log: %1").arg(QString::fromStdString(err)), true);
}

QWidget *MainWindow::createQsoBar(QWidget *parent) {
	// One grid, two rows, so labels and fields line up in columns:
	//   Call  [    ]  Date     [    ]  Start    [    ] [Now]  End [    ] [Now]  MHz [    ]
	//   Grid  [    ]  Comment  [                                    ]  [ Log QSO ]
	// Narrow enough for laptop screens.
	auto *box = new QGroupBox(tr("QSO (UTC)"), parent);
	auto *grid = new QGridLayout(box);
	grid->setHorizontalSpacing(6);
	grid->setVerticalSpacing(4);
	grid->setContentsMargins(8, 4, 8, 6);
	enum { kCallLabel, kCall, kDateLabel, kDate, kStartLabel, kStart, kStartNow, kEndLabel, kEnd, kEndNow, kFreqLabel, kFreq, kStretch };

	auto label = [&](const QString &text, int row, int col) {
		auto *l = new QLabel(text, box);
		l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		grid->addWidget(l, row, col);
		if (col != kCallLabel)
			grid->setColumnMinimumWidth(col, l->sizeHint().width() + 10);
		return l;
	};
	// Every field in a column gets the same width, from the widest sample.
	auto width_for = [&](const QString &widest, int extra = 0) {
		QLineEdit probe;
		return probe.fontMetrics().horizontalAdvance(widest) + 18 + extra;
	};
	const int call_width = width_for("WWWWWWWWW", 20); // nine characters and the clear button
	const int grid_width = width_for("WW00ww");
	// Wide enough for the value and for the grey hint shown while empty.
	const int date_width = std::max(width_for("2026-11-28"), width_for(tr("yyyy-mm-dd")));
	const int time_width = std::max(width_for("23:59:59"), width_for(tr("hh:mm:ss")));
	auto add = [&](QLineEdit *e, int row, int col, int width, const QString &tip) {
		e->setFixedWidth(width);
		e->setToolTip(tip);
		grid->addWidget(e, row, col);
		return e;
	};
	// Date and time: empty until set, with a grey hint; digits typed without
	// separators are tidied up when leaving the field.
	auto date_time = [&](const QString &name, const QString &hint, const QString &regex, auto normalize) {
		auto *e = new QLineEdit(box);
		e->setObjectName(name);
		e->setPlaceholderText(hint);
		e->setValidator(new QRegularExpressionValidator(QRegularExpression(regex), e));
		connect(e, &QLineEdit::editingFinished, e, [e, normalize] {
			QString tidy = normalize(e->text());
			if (tidy != e->text())
				e->setText(tidy);
		});
		return e;
	};
	const QString date_regex = "[0-9]{0,4}-?[0-9]{0,2}-?[0-9]{0,2}";
	const QString time_regex = "[0-9]{0,2}:?[0-9]{0,2}:?[0-9]{0,2}";
	auto validated = [&](const QString &regex) {
		auto *e = new QLineEdit(box);
		e->setValidator(new QRegularExpressionValidator(QRegularExpression(regex), e));
		return e;
	};
	auto now_button = [&](int row, int col, const QString &tip, auto &&slot) {
		auto *b = new QPushButton(tr("Now"), box);
		// Just wide enough for the text, not the style's minimum button width.
		b->setFixedWidth(b->fontMetrics().horizontalAdvance(b->text()) + 24);
		b->setAutoDefault(false);
		b->setFocusPolicy(Qt::NoFocus);
		b->setToolTip(tip);
		connect(b, &QPushButton::clicked, this, slot);
		grid->addWidget(b, row, col);
		return b;
	};

	// Row 0: who and when.
	label(tr("Call"), 0, kCallLabel);
	other_call = validated("[A-Za-z0-9 /]{0,15}");
	other_call->setObjectName("otherCall");
	other_call->setPlaceholderText(tr("click a call sign"));
	other_call->setClearButtonEnabled(true);
	add(other_call, 0, kCall, call_width, tr("The other station. Used for <CALL> in macros. Filled in by the first "
		"station you hear, or by clicking a call sign in the Messages pane."));
	force_upper_case(other_call);
	auto utc_now = [] { return QDateTime::currentDateTimeUtc(); };
	label(tr("Date"), 0, kDateLabel);
	qso_date = add(date_time("qsoDate", tr("yyyy-mm-dd"), date_regex, normalize_qso_date), 0, kDate, date_width,
		tr("UTC, e.g. %1 or %2").arg("2026-11-28", "20261128"));
	label(tr("Start"), 0, kStartLabel);
	qso_start = add(date_time("qsoStart", tr("hh:mm:ss"), time_regex, normalize_qso_time), 0, kStart, time_width,
		tr("UTC, e.g. %1 or %2").arg("14:30:05", "1430"));
	now_button(0, kStartNow, tr("Set date and start time to now"), [this, utc_now] {
		QDateTime now = utc_now();
		qso_date->setText(now.date().toString("yyyy-MM-dd"));
		qso_start->setText(now.time().toString("HH:mm:ss"));
	});
	label(tr("End"), 0, kEndLabel);
	qso_end = add(date_time("qsoEnd", tr("hh:mm:ss"), time_regex, normalize_qso_time), 0, kEnd, time_width,
		tr("UTC, e.g. %1 or %2").arg("14:30:05", "1430"));
	now_button(0, kEndNow, tr("Set end time to now"), [this, utc_now] {
		QDateTime now = utc_now();
		if (qso_date->text().remove('-').trimmed().isEmpty())
			qso_date->setText(now.date().toString("yyyy-MM-dd"));
		qso_end->setText(now.time().toString("HH:mm:ss"));
	});

	label(tr("MHz"), 0, kFreqLabel);
	qso_freq = validated("[0-9]{0,4}([.,][0-9]{0,6})?");
	qso_freq->setObjectName("qsoFreq");
	qso_freq->setPlaceholderText(tr("frequency"));
	add(qso_freq, 0, kFreq, std::max(width_for("2304.1500"), width_for(tr("frequency"))),
		tr("Frequency in MHz, e.g. 145.530 or 14.0705, logged as FREQ. Filled in by the presets above. To type "
			"one, choose Manual Frequency there; the band follows it. It stays for the next QSO. Leave it blank to log no frequency."));
	connect(qso_freq, &QLineEdit::editingFinished, this, [this] {
		if (qso_freq->isModified() && !useTypedFrequency())
			setStatus(tr("%1 MHz is not in an amateur band").arg(qso_freq->text()), true);
	});

	// Row 1: where, and anything worth noting, then log it.
	label(tr("Grid"), 1, kCallLabel);
	qso_grid = add(validated("([A-Ra-r]{2}([0-9]{2}([A-Xa-x]{2})?)?)?"), 1, kCall, grid_width,
		tr("Their Maidenhead locator, up to 6 characters, e.g. JO62qm"));
	label(tr("Comment"), 1, kDateLabel);
	qso_comment = new QLineEdit(box);
	qso_comment->setObjectName("qsoComment");
	qso_comment->setPlaceholderText(tr("optional"));
	qso_comment->setToolTip(tr("Your own note, logged as COMMENT, e.g. ChatterGram via 2m FM. It isn't transmitted. "
		"ADIF files are plain ASCII, so accents are dropped."));
	grid->addWidget(qso_comment, 1, kDate, 1, kEndNow - kDate + 1);
	auto *log_button = new QPushButton(tr("Log QSO"), box);
	log_button->setAutoDefault(false);
	log_button->setToolTip(tr("Write this QSO to the ADIF log, then clear it (%1)")
		.arg(QKeySequence(Qt::CTRL | Qt::Key_L).toString(QKeySequence::NativeText)));
	connect(log_button, &QPushButton::clicked, this, &MainWindow::logQso);
	grid->addWidget(log_button, 1, kFreqLabel, 1, kFreq - kFreqLabel + 1);

	grid->setColumnStretch(kStretch, 1);

	// Every QSO field starts blank; drop values older builds saved on quit.
	QSettings().remove("qso");
	return box;
}

namespace {

bool blank(const QLineEdit *e) {
	QString t = e->text();
	t.remove('-').remove(':');
	return t.trimmed().isEmpty();
}

}

void MainWindow::touchQso() {
	QDateTime now = QDateTime::currentDateTimeUtc();
	if (blank(qso_date))
		qso_date->setText(now.date().toString("yyyy-MM-dd"));
	if (blank(qso_start))
		qso_start->setText(now.time().toString("HH:mm:ss"));
	qso_end->setText(now.time().toString("HH:mm:ss"));
}

void MainWindow::clearQso() {
	other_call->clear();
	qso_date->clear();
	qso_start->clear();
	qso_end->clear();
	qso_grid->clear();
	qso_comment->clear();
}

void MainWindow::loadDemo() {
	demo = true;
	const DemoScene &d = demo_scene();
	const QDateTime now = QDateTime::currentDateTimeUtc();
	const QString other = QString::fromStdString(d.other_call);
	QDateTime first, latest; // the exchange with the other station
	for (const DemoMessage &m : d.messages) {
		LogEntry e;
		e.time = now.addSecs(-m.seconds_ago);
		e.kind = m.kind == DemoMessage::Kind::Received ? LogEntry::Kind::Received
			: m.kind == DemoMessage::Kind::Sent ? LogEntry::Kind::Sent
			: LogEntry::Kind::Info;
		e.call = QString::fromStdString(m.call);
		e.info = QString::fromStdString(m.info);
		e.text = QString::fromStdString(m.text);
		entries.append(e);
		rx->append(e);
		if (e.kind == LogEntry::Kind::Received && e.call == other) {
			last_message = e.text;
			if (!first.isValid())
				first = e.time;
			latest = e.time;
		}
	}
	other_call->setText(other);
	if (first.isValid()) {
		qso_date->setText(first.date().toString("yyyy-MM-dd"));
		qso_start->setText(first.time().toString("HH:mm:ss"));
		qso_end->setText(latest.time().toString("HH:mm:ss"));
	}
	qso_grid->setText(QString::fromStdString(d.other_grid));
	tx->setPlainText(QString::fromStdString(d.draft));
	updateBudget();
}

void MainWindow::logQso() {
	auto fail = [this](QLineEdit *field, const QString &why) {
		setStatus(why, true);
		field->setFocus();
		field->selectAll();
	};
	QString call = other_call->text().trimmed().toUpper();
	if (!validate_call_sign(call.toStdString()).empty())
		return fail(other_call, tr("Enter the other station's call sign to log a QSO"));
	// The QSO ends when it is logged; a blank date or start means it also
	// started now.
	QDateTime now = QDateTime::currentDateTimeUtc();
	now.setTime(QTime(now.time().hour(), now.time().minute(), now.time().second()));
	if (blank(qso_date))
		qso_date->setText(now.date().toString("yyyy-MM-dd"));
	if (blank(qso_start))
		qso_start->setText(now.time().toString("HH:mm:ss"));
	qso_end->setText(now.time().toString("HH:mm:ss"));
	// Ctrl+L doesn't leave the field, so editingFinished may not have run.
	qso_date->setText(normalize_qso_date(qso_date->text()));
	qso_start->setText(normalize_qso_time(qso_start->text()));
	QDate date = QDate::fromString(qso_date->text(), "yyyy-MM-dd");
	if (!date.isValid())
		return fail(qso_date, tr("Enter the QSO date as YYYY-MM-DD (UTC)"));
	QTime start = QTime::fromString(qso_start->text(), "HH:mm:ss");
	if (!start.isValid())
		return fail(qso_start, tr("Enter the start time as HH:MM:SS (UTC)"));
	// Normalise the locator to the usual JO62qm form.
	QString grid = qso_grid->text().trimmed();
	if (grid.size() >= 2)
		grid = grid.left(2).toUpper() + grid.mid(2, 2) + grid.mid(4, 2).toLower() + grid.mid(6);
	if (!grid.isEmpty() && !valid_gridsquare(grid.toStdString()))
		return fail(qso_grid, tr("Their grid square needs 2, 4, 6 or 8 characters, e.g. JO62qm"));
	if (!useTypedFrequency())
		return fail(qso_freq, tr("%1 MHz is not in an amateur band; correct it or leave it blank").arg(qso_freq->text()));
	QDateTime on(date, start, QTimeZone::utc());
	QDateTime off = now < on ? on : now; // a start typed in the future

	AdifRecord r;
	r.call = call.toStdString();
	r.station_callsign = settings.call_sign.toStdString();
	r.time = static_cast<std::time_t>(on.toSecsSinceEpoch());
	r.time_off = static_cast<std::time_t>(off.toSecsSinceEpoch());
	r.band = settings.band.toStdString();
	r.freq_mhz = settings.radio_freq_mhz;
	r.my_gridsquare = settings.my_grid.toStdString();
	r.gridsquare = grid.toStdString();
	r.comment = qso_comment->text().trimmed().toStdString();
	std::string err;
	if (!adif_append(QFile::encodeName(settings.adifPath()).toStdString(), r, CHATTERGRAM_VERSION, err)) {
		setStatus(tr("ADIF log: %1").arg(QString::fromStdString(err)), true);
		return;
	}
	QString span = tr("%1 %2-%3 UTC").arg(date.toString("yyyy-MM-dd"), start.toString("HH:mm"), off.time().toString("HH:mm"));
	log(LogEntry::Kind::Info, call, tr("QSO logged, %1").arg(span));
	setStatus(tr("Logged QSO with %1, %2").arg(call, span), true);
	clearQso();
}

void MainWindow::setOtherStation(const QString &call) {
	// Choosing a new caller starts the QSO now (UTC); choosing the same
	// one again keeps the start already set. Clicking the header's W1AW
	// keeps a W1AW/4 typed for the same station.
	QString current = other_call->text().trimmed();
	bool new_station = !same_station(current.toStdString(), call.toStdString());
	if (new_station || call.contains('/'))
		other_call->setText(call);
	if (new_station || blank(qso_date) || blank(qso_start)) {
		QDateTime now = QDateTime::currentDateTimeUtc();
		qso_date->setText(now.date().toString("yyyy-MM-dd"));
		qso_start->setText(now.time().toString("HH:mm:ss"));
		qso_end->clear();
	}
	setStatus(tr("Other station: %1").arg(call), true);
}

void MainWindow::onEvent(const Event &ev) {
	QString call = QString::fromStdString(ev.call_sign);
	auto from = [&] {
		setStatus(tr("From %1 - Mode %2 - CFO %3 Hz").arg(call).arg(ev.mode).arg(ev.cfo, 0, 'f', 2), true);
	};
	auto heard = [&] {
		// Headers carry the base call: W8MSC/P is heard as W8MSC.
		if (other_call->text().trimmed().isEmpty() && !same_station(call.toStdString(), settings.call_sign.toStdString()))
			other_call->setText(call);
		if (same_station(call.toStdString(), other_call->text().trimmed().toStdString()))
			touchQso();
	};
	// The demo shows signals on the waterfall but keeps its sample
	// conversation: nothing decoded is added.
	if (demo)
		return;
	// Debugging mode: why it did (not) decode, one line of measurements,
	// then likely causes.
	bool debug = settings.debug_mode;
	QString summary = debug ? QString::fromStdString(diagnosis_summary(ev)) : QString();
	QStringList hints;
	if (debug)
		for (const auto &h : diagnosis_hints(ev))
			hints << QString::fromStdString(h);
	auto why = [&](const QString &what) {
		QStringList lines{what};
		if (!summary.isEmpty())
			lines << summary;
		return (lines + hints).join('\n');
	};
	switch (ev.type) {
		case Event::Type::PreambleFail:
			setStatus(tr("Preamble failure"), true);
			if (debug)
				log(LogEntry::Kind::Info, QString(), why(tr("Heard a signal, but its header (call sign and mode) did not decode")));
			break;
		case Event::Type::AudioSaved:
			// Every reception may be recorded; only failed ones are worth a line.
			if (ev.failed)
				log(LogEntry::Kind::Info, QString(), tr("Recorded the failed reception: %1")
					.arg(QDir::toNativeSeparators(QFile::decodeName(ev.payload.c_str()))));
			break;
		case Event::Type::Unsupported:
			from();
			log(LogEntry::Kind::Info, call, tr("Mode %1 unsupported").arg(ev.mode));
			break;
		case Event::Type::Ping:
			from();
			heard();
			log(LogEntry::Kind::Info, call, tr("Received a ping from %1").arg(call));
			logAdif(call, tr("RX: ping"));
			break;
		case Event::Type::Sync:
			from();
			break;
		case Event::Type::HeapError:
			setStatus(tr("Not enough memory"));
			break;
		case Event::Type::DecodeFailed:
			log(LogEntry::Kind::Info, call, why(tr("Decoding failed")));
			break;
		case Event::Type::Received: {
			QString flips = ev.flipped_bits == 1 ? tr("1 bit flip corrected") : tr("%1 bit flips corrected").arg(ev.flipped_bits);
			setStatus(summary.isEmpty() ? flips : summary + " · " + flips, true);
			QString shown = QString::fromUtf8(ev.payload.data(), ev.payload.size());
			QString text = shown.trimmed();
			// Leading spaces stay in the pane: ASCII art needs them.
			while (!shown.isEmpty() && shown.back().isSpace())
				shown.chop(1);
			last_message = text;
			heard();
			// The other station's own report of its grid ("grid EN82") fills
			// their grid square, replacing what was there.
			if (same_station(call.toStdString(), other_call->text().trimmed().toStdString())) {
				QString grid = QString::fromStdString(grid_in_message(text.toStdString()));
				if (!grid.isEmpty() && grid != qso_grid->text()) {
					qso_grid->setText(grid);
					setStatus(tr("Their grid: %1").arg(grid), true);
				}
			}
			log(LogEntry::Kind::Received, call, tr("Received"), shown);
			if (!hints.isEmpty())
				log(LogEntry::Kind::Info, call, hints.join('\n'));
			logAdif(call, tr("RX: %1").arg(text));
			if (settings.call_alert && !same_station(call.toStdString(), settings.call_sign.toStdString()) &&
					message_names_call(text.toStdString(), settings.call_sign.toStdString()))
				playCallAlert();
			break;
		}
	}
}

void MainWindow::playCallAlert() {
	if (settings.alert_goes_to_radio()) {
		// The ding must never reach the radio: it would go out on the air.
		if (!alert_skip_noted)
			log(LogEntry::Kind::Info, QString(), tr("Your call sign was received. The ding did not play because its output "
					"is the radio's; choose another in Settings > Audio."));
		alert_skip_noted = true;
		return;
	}
	std::string error, note;
	if (!alert_audio) {
		alert_audio = std::make_unique<AudioEngine>();
		if (!alert_audio->init(error)) {
			alert_audio.reset();
			setStatus(tr("Ding failed: %1").arg(QString::fromStdString(error)));
			return;
		}
		alert_timer = new QTimer(this);
		alert_timer->setSingleShot(true);
		connect(alert_timer, &QTimer::timeout, this, [this] {
			if (alert_audio)
				alert_audio->stop_playback();
		});
	}
	const int rate = 48000;
	if (!alert_audio->play(call_alert_sound(rate, 1), settings.alert_device.toStdString(), rate, 1, error, note)) {
		setStatus(tr("Ding failed: %1").arg(QString::fromStdString(error)));
		return;
	}
	// Close the device once the chime (0.6 s) has played.
	alert_timer->start(1500);
}

void MainWindow::openSettings() {
	emit refreshDevices();
	// Device lists arrive asynchronously; give the worker a moment so a
	// freshly plugged in device shows up.
	QTimer::singleShot(100, this, [this] {
		SettingsDialog dialog(settings, input_devices, output_devices, backend, this);
		if (dialog.exec() == QDialog::Accepted)
			applySettings(dialog.settings());
	});
}

void MainWindow::clearMessages() {
	if (entries.isEmpty())
		return;
	QSettings s;
	if (s.value("confirmClearReceive", true).toBool()) {
		QMessageBox box(QMessageBox::Question, tr("Clear Messages"),
			tr("Delete all sent and received messages from the Messages pane?"),
			QMessageBox::Yes | QMessageBox::Cancel, this);
		box.setInformativeText(tr("This cannot be undone. Your ADIF log and message log files are not affected."));
		box.setDefaultButton(QMessageBox::Yes);
		auto *dont_ask = new QCheckBox(tr("Don't ask again"), &box);
		box.setCheckBox(dont_ask);
		if (box.exec() != QMessageBox::Yes)
			return;
		if (dont_ask->isChecked())
			s.setValue("confirmClearReceive", false);
	}
	entries.clear();
	rx->clearAll();
}

void MainWindow::about() {
	QMessageBox::about(this, tr("About ChatterGram"),
		tr("<h3>ChatterGram %1</h3>"
		   "<p>Send and receive UTF-8 text messages of up to 170 bytes over audio in about "
		   "a second, with QSO logging for amateur radio.</p>"
		   "<p>Copyright © 2026 Mike Case. Released under the MIT License.</p>"
		   "<p>ChatterGram uses the COFDM modem of Rattlegram by Ahmet Inan (aicodix GmbH, "
		   "0BSD licence) and works over the air with Rattlegram. Built with Qt %2 (LGPL-3.0) "
		   "and miniaudio. See THIRD_PARTY_NOTICES for details.</p>"
		   "<p>ChatterGram needs microphone access to decode messages. Audio is processed "
		   "locally and never leaves this computer.</p>")
			.arg(QApplication::applicationVersion(), QString::fromLatin1(qVersion())));
}

void MainWindow::closeEvent(QCloseEvent *event) {
	settings.save();
	QSettings s;
	s.setValue("window/geometry", saveGeometry());
	s.setValue("window/layout", splitter->saveState());
	event->accept();
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
	// Return inserts a newline; Ctrl+Return (Cmd+Return on macOS) transmits.
	// Handle it here because the editor would otherwise take the key.
	if (watched == tx && event->type() == QEvent::KeyPress) {
		auto *key = static_cast<QKeyEvent *>(event);
		if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && (key->modifiers() & Qt::ControlModifier)) {
			transmitPane();
			return true;
		}
	}
	return QMainWindow::eventFilter(watched, event);
}

void MainWindow::changeEvent(QEvent *event) {
	// Follow light/dark switches for the spectrum line colour.
	if (event->type() == QEvent::PaletteChange && spectrum && spectrum->isVisible())
		emit setSpectrumEnabled(true, spectrum->tint());
	QMainWindow::changeEvent(event);
}

}
