/*
Main window: receive pane, transmit pane, macro buttons and waterfall
*/

#include "main_window.hh"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGridLayout>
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

#include <cmath>
#include <ctime>

#include "adif.hh"
#include "band_plans.hh"

#include "appearance.hh"
#include "macro_dialog.hh"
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

QString describe(const QString &shortcut_text, const QKeySequence &key) {
	return QStringLiteral("%1 (%2)").arg(shortcut_text, key.toString(QKeySequence::NativeText));
}

}

MainWindow::MainWindow(QWidget *parent)
	: QMainWindow(parent), settings(Settings::load()), macros(load_macros()) {
	forget_saved_log();
	apply_appearance(settings.appearance);
	setWindowTitle(QApplication::applicationDisplayName());

	auto *central = new QWidget(this);
	auto *layout = new QVBoxLayout(central);
	layout->setContentsMargins(8, 6, 8, 0);
	layout->setSpacing(6);

	// Station bar.
	auto *station = new QHBoxLayout;
	station->addWidget(new QLabel(tr("Other station:"), central));
	other_call = new QLineEdit(central);
	other_call->setValidator(new QRegularExpressionValidator(QRegularExpression("[A-Za-z0-9 ]{0,9}"), other_call));
	other_call->setPlaceholderText(tr("click a call sign"));
	other_call->setClearButtonEnabled(true);
	// Nine call sign characters plus the clear button.
	other_call->setMinimumWidth(other_call->fontMetrics().horizontalAdvance("WWWWWWWWW") + 24);
	other_call->setMaximumWidth(other_call->minimumWidth());
	other_call->setToolTip(tr("Used for <CALL> in macros. Filled in by the first station you hear, "
		"or by clicking a call sign in the receive pane."));
	connect(other_call, &QLineEdit::textEdited, this, [this](const QString &t) {
		other_call->setText(t.toUpper());
	});
	station->addWidget(other_call);
	station->addSpacing(16);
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
	// Room for the longest label, e.g. "2304.150 USB".
	preset_combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	preset_combo->setMinimumContentsLength(13);
	connect(preset_combo, &QComboBox::currentIndexChanged, this, [this] {
		if (updating_combos)
			return;
		QVariant v = preset_combo->currentData();
		if (!v.isValid())
			return;
		settings.radio_freq_mhz = v.toDouble();
		settings.save();
		if (settings.radio_freq_mhz > 0)
			setStatus(tr("Set your radio to %1 MHz %2").arg(preset_combo->currentText().section(' ', 0, 0),
				preset_combo->currentText().section(' ', 1)), true);
	});
	station->addWidget(preset_combo);
	station->addStretch(1);
	auto *clear_rx = new QPushButton(tr("Clear Received"), central);
	clear_rx->setAutoDefault(false);
	clear_rx->setFocusPolicy(Qt::NoFocus);
	clear_rx->setToolTip(tr("Clear the receive pane (the ADIF log file is kept)"));
	connect(clear_rx, &QPushButton::clicked, this, &MainWindow::clearReceivePane);
	station->addWidget(clear_rx);
	station->addSpacing(8);
	tx_indicator = new QLabel(central);
	tx_indicator->setAlignment(Qt::AlignCenter);
	tx_indicator->setMinimumWidth(110);
	station->addWidget(tx_indicator);
	layout->addLayout(station);
	layout->addLayout(createQsoBar(central));

	splitter = new QSplitter(Qt::Vertical, central);
	splitter->setChildrenCollapsible(false);
	rx = new RxView(splitter);
	connect(rx, &RxView::callClicked, this, &MainWindow::setOtherStation);
	// The QSO fields don't exist yet here; they are created right after.
	connect(rx, &RxView::gridSelected, this, [this](const QString &grid) {
		qso_grid->setText(grid);
		setStatus(tr("Their grid: %1").arg(grid), true);
	});
	connect(rx, &RxView::rstReceivedSelected, this, [this](const QString &rst) {
		qso_rst_rcvd->setText(rst);
		setStatus(tr("RST received: %1").arg(rst), true);
	});
	connect(rx, &RxView::rstSentSelected, this, [this](const QString &rst) {
		qso_rst_sent->setText(rst);
		setStatus(tr("RST sent: %1").arg(rst), true);
	});
	connect(rx, &RxView::copyToTransmit, this, [this](const QString &text) {
		tx->moveCursor(QTextCursor::End);
		tx->insertPlainText(text);
		tx->setFocus();
	});
	splitter->addWidget(rx);
	splitter->addWidget(createTransmitPane());
	spectrum = new SpectrumView(splitter);
	splitter->addWidget(spectrum);
	splitter->setStretchFactor(0, 3);
	splitter->setStretchFactor(1, 1);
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
			QMessageBox::information(this, tr("Station Details Required"),
				tr("Enter your call sign and grid square before transmitting. "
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
	connect(worker, &ModemWorker::event, this, &MainWindow::onEvent);
	connect(worker, &ModemWorker::transmitting, this, &MainWindow::onTransmitting);
	connect(worker, &ModemWorker::listening, this, [this] { setStatus(tr("Listening")); });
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
	startAudio();

	QSettings s;
	if (!restoreGeometry(s.value("window/geometry").toByteArray()))
		resize(820, 760);
	splitter->restoreState(s.value("window/splitter").toByteArray());
	tx->setFocus();
}

MainWindow::~MainWindow() {
	QMetaObject::invokeMethod(worker, &ModemWorker::shutdown, Qt::BlockingQueuedConnection);
	worker_thread.quit();
	worker_thread.wait();
}

QWidget *MainWindow::createTransmitPane() {
	auto *pane = new QWidget(splitter);
	auto *v = new QVBoxLayout(pane);
	v->setContentsMargins(0, 0, 0, 0);
	v->setSpacing(4);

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
	txm->addAction(tr("Clear &Receive Pane…"), this, &MainWindow::clearReceivePane);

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

	QMenu *view = menuBar()->addMenu(tr("&View"));
	QAction *waterfall = view->addAction(tr("&Waterfall"));
	waterfall->setCheckable(true);
	waterfall->setChecked(QSettings().value("window/waterfall", true).toBool());
	waterfall->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_W);
	spectrum->setVisible(waterfall->isChecked());
	connect(waterfall, &QAction::toggled, this, [this](bool on) {
		spectrum->setVisible(on);
		QSettings().setValue("window/waterfall", on);
	});

	QMenu *help = menuBar()->addMenu(tr("&Help"));
	QAction *about_action = help->addAction(tr("&About ChatterGram"), this, &MainWindow::about);
	about_action->setMenuRole(QAction::AboutRole);
	QAction *about_qt = help->addAction(tr("About &Qt"), qApp, &QApplication::aboutQt);
	about_qt->setMenuRole(QAction::AboutQtRole);
}

void MainWindow::updateMacroButtons() {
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
	return ctx;
}

void MainWindow::runMacro(int index) {
	const Macro &m = macros[index];
	if (m.empty()) {
		editMacro(index);
		return;
	}
	MacroResult r = expand_macro(m.text, macroContext());
	if (!r.missing.isEmpty())
		setStatus(tr("Macro F%1: nothing to insert for %2").arg(index + 1).arg(r.missing.join(", ")), true);
	if (r.clear)
		tx->clear();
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
	int i = band_combo->findData(settings.band);
	band_combo->setCurrentIndex(i < 0 ? 0 : i);
	band_combo->setToolTip(tr("Band in use (%1 band plan), written to the BAND field of the ADIF log.")
		.arg(QString::fromLatin1(band_plan_name(settings.band_plan))));
	updating_combos = false;
	rebuildPresetCombo();
}

void MainWindow::rebuildPresetCombo() {
	auto format = [](double mhz) {
		// 3 decimals, or 4 for 12.5 kHz channels such as 70.3125.
		QString f = QString::number(mhz, 'f', 4);
		if (f.endsWith('0'))
			f.chop(1);
		return f;
	};
	updating_combos = true;
	preset_combo->clear();
	const BandPresets *b = band_presets(settings.band_plan, settings.band.toStdString());
	preset_combo->setEnabled(b != nullptr);
	preset_combo->addItem(b ? tr("Frequency") : tr("No band"), 0.0);
	int current = 0;
	if (b) {
		auto add = [&](const std::vector<FrequencyPreset> &list, const QString &mode) {
			preset_combo->insertSeparator(preset_combo->count());
			for (const FrequencyPreset &p : list) {
				preset_combo->addItem(tr("%1 %2").arg(format(p.mhz), mode), p.mhz);
				if (std::fabs(p.mhz - settings.radio_freq_mhz) < 1e-6)
					current = preset_combo->count() - 1;
			}
		};
		add(b->fm, tr("FM"));
		add(b->usb, tr("USB"));
		if (current == 0 && settings.radio_freq_mhz > 0) {
			// A frequency typed into Settings that isn't a preset.
			preset_combo->insertSeparator(preset_combo->count());
			preset_combo->addItem(tr("%1 custom").arg(format(settings.radio_freq_mhz)), settings.radio_freq_mhz);
			current = preset_combo->count() - 1;
		}
		preset_combo->setToolTip(tr("Presets in MHz from the %1 band plan: %2.\n"
			"FM: tune to the channel. USB: set the dial here; the signal sits 0.7-2.3 kHz above it.\n"
			"The selection is logged as FREQ in the ADIF log. Check local band plans and coordination.")
			.arg(QString::fromLatin1(band_plan_name(settings.band_plan)), QString::fromStdString(b->segment)));
	} else {
		preset_combo->setToolTip(tr("Choose a band to see frequency presets."));
	}
	preset_combo->setCurrentIndex(current);
	updating_combos = false;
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
		queue.append({QByteArray::fromStdString(parts[i]), call, label});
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
	log(LogEntry::Kind::Sent, o.call, o.info, QString::fromUtf8(o.payload));
	// Log our own messages (not repeats or pings) against the other station.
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
		my_call->setText(tr("Transmit locked: set call sign and grid"));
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
	QString text = busy ? tr("TX") : tr("RX");
	if (!queue.isEmpty())
		text += tr("  +%1 queued").arg(queue.size());
	tx_indicator->setText(text);
	QColor bg = busy ? QColor(0xc6, 0x28, 0x28) : QColor(0x2e, 0x7d, 0x32);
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
	QString band = settings.band;
	settings = next;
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
	if (input_changed)
		startAudio();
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

void MainWindow::log(LogEntry::Kind kind, const QString &call, const QString &info, const QString &text) {
	LogEntry e;
	e.time = QDateTime::currentDateTime();
	e.kind = kind;
	e.call = call;
	e.info = info;
	e.text = text;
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

QLayout *MainWindow::createQsoBar(QWidget *parent) {
	// Two lines: times on the first, reports, grid and Log on the second,
	// so the window stays narrow enough for laptop screens.
	auto *grid_layout = new QGridLayout;
	grid_layout->setHorizontalSpacing(8);
	grid_layout->setVerticalSpacing(4);
	auto *title = new QLabel(tr("QSO"), parent);
	QFont bold = title->font();
	bold.setBold(true);
	title->setFont(bold);
	grid_layout->addWidget(title, 0, 0);
	auto *row = new QHBoxLayout;
	auto *row2 = new QHBoxLayout;
	row->setSpacing(6);
	row2->setSpacing(6);
	grid_layout->addLayout(row, 0, 1);
	grid_layout->addLayout(row2, 1, 1);
	grid_layout->setColumnStretch(1, 1);
	auto field = [&](const QString &label, const QString &mask, const QString &example) {
		row->addWidget(new QLabel(label, parent));
		auto *e = new QLineEdit(parent);
		e->setInputMask(mask);
		e->setToolTip(tr("UTC, e.g. %1").arg(example));
		e->setFixedWidth(e->fontMetrics().horizontalAdvance(example) + 18);
		row->addWidget(e);
		return e;
	};
	auto now_button = [&](const QString &tip, auto &&slot) {
		auto *b = new QPushButton(tr("Now"), parent);
		b->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
		b->setMaximumWidth(b->fontMetrics().horizontalAdvance(b->text()) + 28);
		b->setAutoDefault(false);
		b->setFocusPolicy(Qt::NoFocus);
		b->setToolTip(tip);
		connect(b, &QPushButton::clicked, this, slot);
		row->addWidget(b);
		row->addSpacing(8);
	};
	auto utc_now = [] { return QDateTime::currentDateTimeUtc(); };
	qso_date = field(tr("Date"), "9999-99-99;_", "2026-11-28");
	row->addSpacing(8);
	qso_start = field(tr("Start"), "99:99:99;_", "23:59:59");
	now_button(tr("Set date and start time to now"), [this, utc_now] {
		QDateTime now = utc_now();
		qso_date->setText(now.date().toString("yyyy-MM-dd"));
		qso_start->setText(now.time().toString("HH:mm:ss"));
	});
	qso_end = field(tr("End"), "99:99:99;_", "23:59:59");
	now_button(tr("Set end time to now"), [this, utc_now] {
		QDateTime now = utc_now();
		if (qso_date->text().remove('-').trimmed().isEmpty())
			qso_date->setText(now.date().toString("yyyy-MM-dd"));
		qso_end->setText(now.time().toString("HH:mm:ss"));
	});
	row->addWidget(new QLabel(tr("(UTC)"), parent));
	row->addStretch(1);
	auto text_field = [&](const QString &label, const QString &tip, const QString &regex, const QString &widest) {
		row2->addWidget(new QLabel(label, parent));
		auto *e = new QLineEdit(parent);
		e->setValidator(new QRegularExpressionValidator(QRegularExpression(regex), e));
		e->setToolTip(tip);
		e->setFixedWidth(e->fontMetrics().horizontalAdvance(widest) + 14);
		row2->addWidget(e);
		return e;
	};
	// Classic RST ("59", "599") or a dB report ("-12") as digital modes use.
	const QString rst = "[-+]?[0-9]{0,3}";
	qso_rst_sent = text_field(tr("RST sent"), tr("Signal report you sent, e.g. 59 or -10"), rst, "-599");
	row2->addSpacing(4);
	qso_rst_rcvd = text_field(tr("rcvd"), tr("Signal report you received"), rst, "-599");
	row2->addSpacing(8);
	qso_grid = text_field(tr("Grid"), tr("Their Maidenhead locator, e.g. JO62qm"),
		"([A-Ra-r]{2}([0-9]{2}([A-Xa-x]{2}([0-9]{2})?)?)?)?", "WW00ww00");
	row2->addStretch(1);
	auto *log_button = new QPushButton(tr("Log QSO"), parent);
	log_button->setAutoDefault(false);
	log_button->setToolTip(tr("Write this QSO to the ADIF log, then clear it (%1)")
		.arg(QKeySequence(Qt::CTRL | Qt::Key_L).toString(QKeySequence::NativeText)));
	connect(log_button, &QPushButton::clicked, this, &MainWindow::logQso);
	row2->addWidget(log_button);

	// Every QSO field starts blank; drop values older builds saved on quit.
	QSettings().remove("qso");
	return grid_layout;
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
	qso_rst_sent->clear();
	qso_rst_rcvd->clear();
	qso_grid->clear();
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
	QDate date = QDate::fromString(qso_date->text(), "yyyy-MM-dd");
	if (!date.isValid())
		return fail(qso_date, tr("Enter the QSO date as YYYY-MM-DD (UTC)"));
	QTime start = QTime::fromString(qso_start->text(), "HH:mm:ss");
	if (!start.isValid())
		return fail(qso_start, tr("Enter the start time as HH:MM:SS (UTC)"));
	if (blank(qso_end))
		qso_end->setText(QDateTime::currentDateTimeUtc().time().toString("HH:mm:ss"));
	QTime end = QTime::fromString(qso_end->text(), "HH:mm:ss");
	if (!end.isValid())
		return fail(qso_end, tr("Enter the end time as HH:MM:SS (UTC)"));
	// Normalise the locator to the usual JO62qm form.
	QString grid = qso_grid->text().trimmed();
	if (grid.size() >= 2)
		grid = grid.left(2).toUpper() + grid.mid(2, 2) + grid.mid(4, 2).toLower() + grid.mid(6);
	if (!grid.isEmpty() && !valid_gridsquare(grid.toStdString()))
		return fail(qso_grid, tr("Their grid square needs 2, 4, 6 or 8 characters, e.g. JO62qm"));
	QDateTime on(date, start, QTimeZone::utc());
	QDateTime off(date, end, QTimeZone::utc());
	if (off < on)
		off = off.addDays(1); // the QSO ran past midnight UTC

	AdifRecord r;
	r.call = call.toStdString();
	r.station_callsign = settings.call_sign.toStdString();
	r.time = static_cast<std::time_t>(on.toSecsSinceEpoch());
	r.time_off = static_cast<std::time_t>(off.toSecsSinceEpoch());
	r.band = settings.band.toStdString();
	r.freq_mhz = settings.radio_freq_mhz;
	r.my_gridsquare = settings.my_grid.toStdString();
	r.gridsquare = grid.toStdString();
	r.rst_sent = qso_rst_sent->text().trimmed().toStdString();
	r.rst_rcvd = qso_rst_rcvd->text().trimmed().toStdString();
	std::string err;
	if (!adif_append(QFile::encodeName(settings.adifPath()).toStdString(), r, CHATTERGRAM_VERSION, err)) {
		setStatus(tr("ADIF log: %1").arg(QString::fromStdString(err)), true);
		return;
	}
	QString span = tr("%1 %2-%3 UTC").arg(date.toString("yyyy-MM-dd"), start.toString("HH:mm"), end.toString("HH:mm"));
	log(LogEntry::Kind::Info, call, tr("QSO logged, %1").arg(span));
	setStatus(tr("Logged QSO with %1, %2").arg(call, span), true);
	clearQso();
}

void MainWindow::setOtherStation(const QString &call) {
	other_call->setText(call);
	setStatus(tr("Other station: %1").arg(call), true);
}

void MainWindow::onEvent(const Event &ev) {
	QString call = QString::fromStdString(ev.call_sign);
	auto from = [&] {
		setStatus(tr("From %1 - Mode %2 - CFO %3 Hz").arg(call).arg(ev.mode).arg(ev.cfo, 0, 'f', 2), true);
	};
	auto heard = [&] {
		if (other_call->text().trimmed().isEmpty() && call != settings.call_sign)
			other_call->setText(call);
		if (call == other_call->text().trimmed())
			touchQso();
	};
	switch (ev.type) {
		case Event::Type::PreambleFail:
			setStatus(tr("Preamble failure"), true);
			break;
		case Event::Type::Unsupported:
			from();
			log(LogEntry::Kind::Info, call, tr("Mode %1 unsupported").arg(ev.mode));
			break;
		case Event::Type::Ping:
			from();
			heard();
			log(LogEntry::Kind::Info, call, tr("Got ping"));
			logAdif(call, tr("RX: ping"));
			break;
		case Event::Type::Sync:
			from();
			break;
		case Event::Type::HeapError:
			setStatus(tr("Not enough memory"));
			break;
		case Event::Type::DecodeFailed:
			log(LogEntry::Kind::Info, call, tr("Decoding failed"));
			break;
		case Event::Type::Received: {
			setStatus(ev.flipped_bits == 1 ? tr("1 bit flip corrected") : tr("%1 bit flips corrected").arg(ev.flipped_bits), true);
			QString text = QString::fromUtf8(ev.payload.data(), ev.payload.size()).trimmed();
			last_message = text;
			heard();
			log(LogEntry::Kind::Received, call, tr("Received"), text);
			logAdif(call, tr("RX: %1").arg(text));
			if (settings.repeater)
				repeat(ev);
			break;
		}
	}
}

void MainWindow::repeat(const Event &ev) {
	if (!settings.station_complete())
		return;
	QByteArray payload(ev.payload.data(), ev.payload.size());
	QString call = QString::fromStdString(ev.call_sign);
	QDateTime now = QDateTime::currentDateTime();
	for (auto it = repeated.begin(); it != repeated.end();) {
		if (it->time.secsTo(now) < settings.repeater_debounce) {
			if (it->call == call && it->payload == payload) {
				setStatus(tr("Ignoring"), true);
				return;
			}
			++it;
		} else {
			it = repeated.erase(it);
		}
	}
	if (settings.repeater_debounce > 0)
		repeated.append({now, call, payload});
	// Repeat under the original sender's call sign, as the Android app does.
	// Repeats go through the queue, so several arriving close together are
	// sent one after another instead of cutting each other off.
	++repeats_pending;
	QTimer::singleShot(1000 * settings.repeater_delay, this, [this, payload, call] {
		--repeats_pending;
		queue.append({payload, call, tr("Repeated")});
		if (!is_transmitting && !gap_timer->isActive())
			sendNext();
		updateTxIndicator();
	});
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

void MainWindow::clearReceivePane() {
	if (entries.isEmpty())
		return;
	QSettings s;
	if (s.value("confirmClearReceive", true).toBool()) {
		QMessageBox box(QMessageBox::Question, tr("Clear Receive Pane"),
			tr("Delete all received and sent messages from the receive pane?"),
			QMessageBox::Yes | QMessageBox::Cancel, this);
		box.setInformativeText(tr("This cannot be undone. Your ADIF log file is not affected."));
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
	s.setValue("window/splitter", splitter->saveState());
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
