/*
Preferences: call sign, transmit, receive and PTT settings
*/

#include "settings_dialog.hh"

#include "gps_source.hh"
#include "serial_gps.hh"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QUrl>
#include <QVBoxLayout>

#include "adif.hh"

namespace chattergram {

namespace {

QComboBox *device_combo(const QStringList &devices, const QString &current, QWidget *parent) {
	auto *c = new QComboBox(parent);
	c->addItem(QObject::tr("System Default"), QString());
	for (const QString &d : devices)
		c->addItem(d, d);
	if (!current.isEmpty()) {
		int i = c->findData(current);
		if (i < 0) {
			// Keep a remembered but currently unplugged device selectable.
			c->addItem(QObject::tr("%1 (not connected)").arg(current), current);
			i = c->count() - 1;
		}
		c->setCurrentIndex(i);
	}
	return c;
}

QComboBox *rate_combo(int current, QWidget *parent) {
	auto *c = new QComboBox(parent);
	for (int r : supported_rates())
		c->addItem(QObject::tr("%1 Hz").arg(r), r);
	c->setCurrentIndex(std::max(0, c->findData(current)));
	return c;
}

QComboBox *channel_combo(Channel current, bool decoder, QWidget *parent) {
	auto *c = new QComboBox(parent);
	c->addItem(QObject::tr("Mono"), static_cast<int>(Channel::Mono));
	c->addItem(QObject::tr("Stereo, left channel"), static_cast<int>(Channel::Left));
	c->addItem(QObject::tr("Stereo, right channel"), static_cast<int>(Channel::Right));
	if (decoder)
		c->addItem(QObject::tr("Stereo, sum of both"), static_cast<int>(Channel::Sum));
	c->addItem(QObject::tr("Stereo, analytic (I/Q)"), static_cast<int>(Channel::Analytic));
	c->setCurrentIndex(std::max(0, c->findData(static_cast<int>(current))));
	return c;
}

QComboBox *choice_combo(const QList<QPair<QString, int>> &choices, int current, QWidget *parent) {
	auto *c = new QComboBox(parent);
	for (const auto &ch : choices)
		c->addItem(ch.first, ch.second);
	c->setCurrentIndex(std::max(0, c->findData(current)));
	return c;
}

}

SettingsDialog::SettingsDialog(const Settings &s, const QStringList &inputs, const QStringList &outputs,
	const QString &backend, QWidget *parent) : QDialog(parent), base(s) {
	setWindowTitle(tr("Settings"));
	auto *layout = new QVBoxLayout(this);
	auto *tabs = new QTabWidget(this);
	layout->addWidget(tabs);
	auto page = [tabs](const QString &title) {
		auto *w = new QWidget(tabs);
		auto *v = new QVBoxLayout(w);
		tabs->addTab(w, title);
		return v;
	};
	QVBoxLayout *station_page = page(tr("Station && Log"));
	QVBoxLayout *audio_page = page(tr("Audio"));
	QVBoxLayout *ptt_page = page(tr("PTT"));
	QVBoxLayout *gps_page = page(tr("GPS"));
	QVBoxLayout *appearance_page = page(tr("Appearance"));
	QVBoxLayout *debug_page = page(tr("Debugging"));
	{
		auto *box = new QGroupBox(tr("Appearance"), this);
		auto *form = new QFormLayout(box);
		appearance = new QComboBox(box);
		appearance->addItem(tr("Same as system"), static_cast<int>(Appearance::System));
		appearance->addItem(tr("Light"), static_cast<int>(Appearance::Light));
		appearance->addItem(tr("Dark"), static_cast<int>(Appearance::Dark));
		appearance->setCurrentIndex(appearance->findData(static_cast<int>(s.appearance)));
		form->addRow(tr("Mode:"), appearance);
		appearance_page->addWidget(box);
		appearance_page->addStretch(1);
	}

	auto *station = new QGroupBox(tr("Station"), this);
	auto *station_form = new QFormLayout(station);
	call_sign = new QLineEdit(s.call_sign, station);
	call_sign->setPlaceholderText(tr("required, e.g. W1AW, W1AW/P or VE3/W1AW"));
	call_sign->setValidator(new QRegularExpressionValidator(QRegularExpression("[A-Za-z0-9 /]{0,15}"), call_sign));
	force_upper_case(call_sign);
	station_form->addRow(tr("Call sign:"), call_sign);
	my_grid = new QLineEdit(s.my_grid, station);
	my_grid->setValidator(new QRegularExpressionValidator(
		QRegularExpression("([A-Ra-r]{2}([0-9]{2}([A-Xa-x]{2}([0-9]{2})?)?)?)?"), my_grid));
	my_grid->setPlaceholderText(tr("optional, e.g. FN31 or JO62qm"));
	station_form->addRow(tr("Grid square:"), my_grid);
	station_hint = new QLabel(station);
	station_hint->setWordWrap(true);
	station_form->addRow(station_hint);
	band_plan = new QComboBox(station);
	for (BandPlan p : {BandPlan::US, BandPlan::IARU_R1})
		band_plan->addItem(QString::fromLatin1(band_plan_name(p)), static_cast<int>(p));
	// Only frequencies open to US amateurs for now; other regions are shown
	// greyed out until they are added (Region 1 has bands, such as 4 m,
	// that US stations may not use).
	if (auto *model = qobject_cast<QStandardItemModel *>(band_plan->model())) {
		QStandardItem *r1 = model->item(band_plan->findData(static_cast<int>(BandPlan::IARU_R1)));
		r1->setEnabled(false);
		r1->setText(tr("%1 (coming later)").arg(r1->text()));
	}
	band_plan->setCurrentIndex(band_plan->findData(static_cast<int>(BandPlan::US)));
	band_plan->setToolTip(tr("Decides which bands and frequency presets the main window offers. "
		"Only the US band plan is available for now."));
	station_form->addRow(tr("Band plan:"), band_plan);
	station_page->addWidget(station);

	auto *tx = new QGroupBox(tr("Transmit"), this);
	auto *tx_form = new QFormLayout(tx);
	out_device = device_combo(outputs, s.output.device, tx);
	tx_form->addRow(tr("Output device:"), out_device);
	out_rate = rate_combo(s.output.rate, tx);
	tx_form->addRow(tr("Sample rate:"), out_rate);
	out_channel = channel_combo(s.output.channel, false, tx);
	tx_form->addRow(tr("Channel:"), out_channel);
	carrier = new QSpinBox(tx);
	carrier->setSingleStep(50);
	carrier->setSuffix(tr(" Hz"));
	carrier->setRange(s.min_carrier(), s.max_carrier());
	carrier->setValue(s.carrier_frequency);
	ultrasonic = new QCheckBox(tr("Allow ultrasonic carrier"), tx);
	ultrasonic->setChecked(s.ultrasonic);
	ultrasonic->setToolTip(tr("Raises the carrier limit above 3000 Hz. Only use this if your speakers, microphones and the people around you are fine with it."));
	tx_form->addRow(tr("Carrier frequency:"), carrier);
	tx_form->addRow(QString(), ultrasonic);
	noise = choice_combo({{tr("None"), 0}, {tr("¼ second"), 1}, {tr("½ second"), 3}, {tr("1 second"), 6},
		{tr("2 seconds"), 11}, {tr("4 seconds"), 22}}, s.noise_symbols, tx);
	noise->setToolTip(tr("Noise before the message gives automatic gain control and VOX time to settle."));
	tx_form->addRow(tr("Leading noise:"), noise);
	fancy = new QCheckBox(tr("Draw call sign into the spectrogram"), tx);
	fancy->setChecked(s.fancy_header);
	tx_form->addRow(tr("Fancy header:"), fancy);
	audio_page->addWidget(tx);

	auto *rx = new QGroupBox(tr("Receive"), this);
	auto *rx_form = new QFormLayout(rx);
	in_device = device_combo(inputs, s.input.device, rx);
	rx_form->addRow(tr("Input device:"), in_device);
	in_rate = rate_combo(s.input.rate, rx);
	rx_form->addRow(tr("Sample rate:"), in_rate);
	in_channel = channel_combo(s.input.channel, true, rx);
	rx_form->addRow(tr("Channel:"), in_channel);
	keep_awake = new QCheckBox(tr("Keep the computer awake while ChatterGram is open"), rx);
	keep_awake->setChecked(s.keep_awake);
	keep_awake->setToolTip(tr("Sleep stops all audio, so messages would be missed, and USB radio "
		"interfaces don't always recover from it. The screen saver and display sleep still work."));
	rx_form->addRow(QString(), keep_awake);

	auto *alert = new QGroupBox(tr("Call Sign Alert"), this);
	auto *alert_form = new QFormLayout(alert);
	call_alert = new QCheckBox(tr("Ding when my call sign is received"), alert);
	call_alert->setChecked(s.call_alert);
	call_alert->setToolTip(tr("Plays a short chime when a received message names your call sign, "
			"including forms such as W8MSC/P or VE3/W8MSC."));
	alert_form->addRow(QString(), call_alert);
	alert_device = device_combo(outputs, s.alert_device, alert);
	alert_form->addRow(tr("Ding output:"), alert_device);
	alert_note = new QLabel(alert);
	alert_note->setWordWrap(true);
	alert_form->addRow(QString(), alert_note);
	auto update_alert = [this] {
		alert_device->setEnabled(call_alert->isChecked());
		bool radio = alert_device->currentData().toString() == out_device->currentData().toString();
		alert_note->setText(call_alert->isChecked() && radio
				? tr("This is also the transmit output, which feeds the radio, so the ding "
						"will not play. Choose your speakers or headphones.")
				: QString());
		alert_note->setVisible(!alert_note->text().isEmpty());
	};
	connect(call_alert, &QCheckBox::toggled, this, update_alert);
	connect(alert_device, &QComboBox::currentIndexChanged, this, update_alert);
	connect(out_device, &QComboBox::currentIndexChanged, this, update_alert);
	update_alert();
	audio_page->addWidget(rx);
	audio_page->addWidget(alert);

	{
		auto *box = new QGroupBox(tr("Debugging"), this);
		auto *form = new QFormLayout(box);
		debug_mode = new QCheckBox(tr("Debugging mode"), box);
		debug_mode->setChecked(s.debug_mode);
		debug_mode->setToolTip(tr("Explains each reception in the Messages pane: why it failed to decode "
			"(signal-to-noise ratio, input level, likely causes), and the SNR of messages that did "
			"decode. Also records receptions as WAV files, to look into later with "
			"chattergram-cli decode -v FILE."));
		form->addRow(QString(), debug_mode);
		recording = new QComboBox(box);
		recording->addItem(tr("Failed receptions"), int(Recording::Failed));
		recording->addItem(tr("All receptions"), int(Recording::All));
		recording->addItem(tr("Nothing"), int(Recording::Off));
		recording->setCurrentIndex(recording->findData(int(s.recording)));
		recording->setToolTip(tr("Each recording holds one transmission and half a second around it, "
			"usually at 8 kHz: about 50-100 KB."));
		auto *record_row = new QHBoxLayout;
		record_row->addWidget(recording, 1);
		auto *open_recordings = new QPushButton(tr("Open Folder"), box);
		open_recordings->setToolTip(Settings::recordings_dir());
		connect(open_recordings, &QPushButton::clicked, this, [] {
			QDir().mkpath(Settings::recordings_dir());
			QDesktopServices::openUrl(QUrl::fromLocalFile(Settings::recordings_dir()));
		});
		record_row->addWidget(open_recordings);
		form->addRow(tr("Record:"), record_row);
		max_recordings = new QSpinBox(box);
		max_recordings->setRange(kMinRecordings, kMaxRecordings);
		max_recordings->setValue(s.recording_limits.max_files);
		max_recordings->setSuffix(tr(" recordings"));
		form->addRow(tr("Keep at most:"), max_recordings);
		max_megabytes = new QSpinBox(box);
		max_megabytes->setRange(kMinRecordingMb, kMaxRecordingMb);
		max_megabytes->setValue(s.recording_limits.max_megabytes);
		max_megabytes->setSuffix(tr(" MB"));
		max_megabytes->setToolTip(tr("When either limit is reached, the oldest recordings are deleted."));
		form->addRow(tr("Use at most:"), max_megabytes);
		auto update = [this] {
			bool on = debug_mode->isChecked();
			bool rec = on && recording->currentData().toInt() != int(Recording::Off);
			recording->setEnabled(on);
			max_recordings->setEnabled(rec);
			max_megabytes->setEnabled(rec);
		};
		connect(debug_mode, &QCheckBox::toggled, this, update);
		connect(recording, &QComboBox::currentIndexChanged, this, update);
		update();
		debug_page->addWidget(box);
		debug_page->addStretch(1);
	}

	{
		auto *box = new QGroupBox(tr("Push to Talk"), this);
		auto *form = new QFormLayout(box);
		ptt_method = new QComboBox(box);
		ptt_method->addItem(tr("None (use the radio's VOX)"), static_cast<int>(PttMethod::None));
		ptt_method->addItem(tr("Serial port, RTS line"), static_cast<int>(PttMethod::SerialRts));
		ptt_method->addItem(tr("Serial port, DTR line"), static_cast<int>(PttMethod::SerialDtr));
		ptt_method->addItem(tr("CM108 USB audio, HID GPIO"), static_cast<int>(PttMethod::Cm108));
		ptt_method->setCurrentIndex(std::max(0, ptt_method->findData(static_cast<int>(s.ptt.method))));
		ptt_method->setToolTip(tr("Digirig: serial RTS. AIOC: CM108 (default firmware) or serial DTR."));
		form->addRow(tr("Method:"), ptt_method);
		auto *port_row = new QHBoxLayout;
		ptt_port = new QComboBox(box);
		ptt_port->setEditable(true);
		ptt_port->setInsertPolicy(QComboBox::NoInsert);
		ptt_port->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		ptt_port->setMinimumContentsLength(28);
		port_row->addWidget(ptt_port, 1);
		auto *rescan = new QPushButton(tr("Rescan"), box);
		rescan->setAutoDefault(false);
		port_row->addWidget(rescan);
		form->addRow(tr("Port:"), port_row);
		ptt_gpio = new QSpinBox(box);
		ptt_gpio->setRange(kCm108MinGpio, kCm108MaxGpio);
		ptt_gpio->setValue(s.ptt.gpio);
		ptt_gpio->setToolTip(tr("GPIO pin wired to PTT. The AIOC and most CM108 interfaces use 3."));
		form->addRow(tr("GPIO:"), ptt_gpio);
		auto ms_spin = [box](int value, const QString &tip) {
			auto *sp = new QSpinBox(box);
			sp->setRange(0, kPttMaxDelayMs);
			sp->setSingleStep(50);
			sp->setSuffix(QObject::tr(" ms"));
			sp->setValue(value);
			sp->setToolTip(tip);
			return sp;
		};
		ptt_lead = ms_spin(s.ptt.lead_ms, tr("Time between keying the radio and starting the audio, so the "
			"transmitter (and a repeater, if you use one) is on the air before the signal begins."));
		form->addRow(tr("Key-up delay:"), ptt_lead);
		ptt_tail = ms_spin(s.ptt.tail_ms, tr("Time the radio stays keyed after the audio, so sound card "
			"buffering doesn't cut off the end of the signal."));
		form->addRow(tr("Tail:"), ptt_tail);
		auto *note = new QLabel(tr("The port is opened when you press OK. Send a ping to test."), box);
		note->setWordWrap(true);
		note->setEnabled(false);
		form->addRow(QString(), note);
#ifndef Q_OS_MACOS
		auto *linux_note = new QLabel(tr("Linux: serial ports need membership in the dialout group, CM108 "
			"devices a udev rule (see README)."), box);
		linux_note->setWordWrap(true);
		linux_note->setEnabled(false);
		form->addRow(QString(), linux_note);
#endif
		ptt_page->addWidget(box);
		ptt_page->addStretch(1);
		fillPttPorts(s.ptt.port);
		auto update = [this] {
			auto m = static_cast<PttMethod>(ptt_method->currentData().toInt());
			ptt_port->setEnabled(m != PttMethod::None);
			ptt_gpio->setEnabled(m == PttMethod::Cm108);
			ptt_lead->setEnabled(m != PttMethod::None);
			ptt_tail->setEnabled(m != PttMethod::None);
		};
		connect(ptt_method, &QComboBox::currentIndexChanged, this, [this, update] {
			// Serial and HID ports aren't interchangeable, so start over
			// from the new method's first port.
			fillPttPorts(QString());
			update();
		});
		connect(rescan, &QPushButton::clicked, this, [this] { fillPttPorts(pttPort()); });
		update();
	}

	{
		// Position for the <GPS> macro.
		auto *box = new QGroupBox(tr("GPS"), this);
		auto *form = new QFormLayout(box);
		auto *port_row = new QHBoxLayout;
		gps_port = new QComboBox(box);
		gps_port->setEditable(true);
		gps_port->setInsertPolicy(QComboBox::NoInsert);
		gps_port->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		gps_port->setMinimumContentsLength(28);
		gps_port->setToolTip(tr("A GPS receiver on a serial or USB port, or the computer's own location."));
		port_row->addWidget(gps_port, 1);
		auto *rescan = new QPushButton(tr("Rescan"), box);
		rescan->setAutoDefault(false);
		port_row->addWidget(rescan);
		form->addRow(tr("Source:"), port_row);
		gps_baud = new QComboBox(box);
		for (int b : gps_baud_rates())
			gps_baud->addItem(QString::number(b), b);
		gps_baud->setCurrentIndex(std::max(0, gps_baud->findData(s.gps.baud)));
		gps_baud->setToolTip(tr("Most USB GPS receivers use 9600, older ones 4800."));
		form->addRow(tr("Baud rate:"), gps_baud);
		auto *note = new QLabel(tr("Used by the <GPS> macro tag, which inserts your position as an NMEA 0183 GGA "
			"sentence. The GPS is read only while a macro uses <GPS>."), box);
		note->setWordWrap(true);
		note->setEnabled(false);
		form->addRow(QString(), note);
		gps_page->addWidget(box);
		gps_page->addStretch(1);
		fillGpsPorts(s.gps.port);
		auto update = [this] { gps_baud->setEnabled(!gpsPort().isEmpty()); };
		connect(gps_port, &QComboBox::currentIndexChanged, this, update);
		connect(gps_port, &QComboBox::editTextChanged, this, update);
		connect(rescan, &QPushButton::clicked, this, [this] { fillGpsPorts(gpsPort()); });
		update();
	}

	auto *logbox = new QGroupBox(tr("ADIF Log"), this);
	auto *log_form = new QFormLayout(logbox);
	auto *path_row = new QHBoxLayout;
	adif_path = new QLineEdit(s.adif_path, logbox);
	adif_path->setPlaceholderText(Settings::default_adif_path());
	path_row->addWidget(adif_path, 1);
	auto *browse = new QPushButton(tr("Choose…"), logbox);
	browse->setAutoDefault(false);
	connect(browse, &QPushButton::clicked, this, [this] {
		QString current = adif_path->text().isEmpty() ? Settings::default_adif_path() : adif_path->text();
		QString f = QFileDialog::getSaveFileName(this, tr("ADIF Log File"), current, tr("ADIF files (*.adif)"),
			nullptr, QFileDialog::DontConfirmOverwrite);
		if (!f.isEmpty())
			adif_path->setText(f);
	});
	path_row->addWidget(browse);
	log_form->addRow(tr("File:"), path_row);
	auto *qso_note = new QLabel(tr("Log QSO in the main window writes one record per contact."), logbox);
	qso_note->setEnabled(false);
	log_form->addRow(QString(), qso_note);
	adif_log_messages = new QCheckBox(tr("Also log every received message automatically"), logbox);
	adif_log_messages->setChecked(s.adif_log_messages);
	adif_log_messages->setToolTip(tr("One record per message. Leave off if you upload to LoTW, eQSL or "
		"Club Log: logged QSOs would appear twice."));
	log_form->addRow(QString(), adif_log_messages);
	adif_log_sent = new QCheckBox(tr("…and messages I send to the other station"), logbox);
	adif_log_sent->setChecked(s.adif_log_sent);
	log_form->addRow(QString(), adif_log_sent);
	radio_freq = new QDoubleSpinBox(logbox);
	radio_freq->setRange(0, 300000);
	radio_freq->setDecimals(6);
	radio_freq->setSingleStep(0.001);
	radio_freq->setSuffix(tr(" MHz"));
	radio_freq->setSpecialValueText(tr("not logged"));
	radio_freq->setValue(s.radio_freq_mhz);
	radio_freq->setToolTip(tr("Dial frequency of your radio, for the FREQ field. It is only logged "
		"when it lies in the band selected in the main window (or when no band is selected). "
		"Leave at 0 when you are not on a radio."));
	log_form->addRow(tr("Radio frequency:"), radio_freq);
	connect(adif_log_messages, &QCheckBox::toggled, adif_log_sent, &QCheckBox::setEnabled);
	adif_log_sent->setEnabled(s.adif_log_messages);
	station_page->addWidget(logbox);

	auto *msgbox = new QGroupBox(tr("Message Log"), this);
	auto *msg_form = new QFormLayout(msgbox);
	auto *msg_row = new QHBoxLayout;
	message_log_path = new QLineEdit(s.message_log_path, msgbox);
	// The default follows the ADIF log's folder, also while it is edited here.
	auto default_msg_path = [this] {
		Settings t;
		t.adif_path = adif_path->text().trimmed();
		return t.default_message_log_path();
	};
	message_log_path->setPlaceholderText(default_msg_path());
	connect(adif_path, &QLineEdit::textChanged, this, [this, default_msg_path] {
		message_log_path->setPlaceholderText(default_msg_path());
	});
	msg_row->addWidget(message_log_path, 1);
	auto *msg_browse = new QPushButton(tr("Choose…"), msgbox);
	msg_browse->setAutoDefault(false);
	connect(msg_browse, &QPushButton::clicked, this, [this, default_msg_path] {
		QString current = message_log_path->text().isEmpty() ? default_msg_path() : message_log_path->text();
		QString f = QFileDialog::getSaveFileName(this, tr("Message Log File"), current, tr("Text files (*.txt)"),
			nullptr, QFileDialog::DontConfirmOverwrite);
		if (f.isEmpty())
			return;
		if (!f.endsWith(".txt", Qt::CaseInsensitive))
			f += ".txt";
		message_log_path->setText(f);
	});
	msg_row->addWidget(msg_browse);
	msg_form->addRow(tr("File:"), msg_row);
	auto *msg_note = new QLabel(tr("Every message sent and received is appended here as plain text (UTC)."), msgbox);
	msg_note->setEnabled(false);
	msg_form->addRow(QString(), msg_note);
	station_page->addWidget(msgbox);
	station_page->addStretch(1);

	auto *info = new QLabel(tr("Audio backend: %1").arg(backend), this);
	info->setEnabled(false);
	audio_page->addWidget(info);
	audio_page->addStretch(1);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	// Both may be left empty so other settings can still be saved, but
	// transmitting stays locked until the call sign is filled in. The grid
	// square is optional.
	auto validate = [this, buttons] {
		QString call = call_sign->text().trimmed();
		QString grid = my_grid->text();
		bool call_ok = validate_call_sign(call.toStdString()).empty();
		bool grid_ok = valid_station_grid(grid);
		buttons->button(QDialogButtonBox::Ok)->setEnabled((call.isEmpty() || call_ok) && (grid.isEmpty() || grid_ok));
		if (call_ok && (grid.isEmpty() || grid_ok)) {
			QString header = QString::fromStdString(header_call_sign(call.toStdString()));
			// The header has no room for a slash: say what goes on the air.
			station_hint->setText(call.contains('/')
					? tr("Transmitting is unlocked. Transmissions identify you as %1; <MYCALL> in your "
						 "messages sends %2.").arg(header.toUpper(), call.toUpper())
					: tr("Transmitting is unlocked."));
			station_hint->setStyleSheet(QString());
		} else {
			station_hint->setText(tr("Your call sign is required before ChatterGram will transmit. "
				"The grid square is optional (4 or 6 characters)."));
			station_hint->setStyleSheet(QStringLiteral("QLabel { color: #c62828; }"));
		}
	};
	connect(call_sign, &QLineEdit::textChanged, this, validate);
	connect(my_grid, &QLineEdit::textChanged, this, validate);
	validate();
	if (!validate_call_sign(call_sign->text().trimmed().toStdString()).empty())
		call_sign->setFocus();
	else if (!valid_station_grid(my_grid->text()))
		my_grid->setFocus();

	connect(out_rate, &QComboBox::currentIndexChanged, this, &SettingsDialog::updateCarrierRange);
	connect(out_channel, &QComboBox::currentIndexChanged, this, &SettingsDialog::updateCarrierRange);
	connect(ultrasonic, &QCheckBox::toggled, this, &SettingsDialog::updateCarrierRange);
	updateCarrierRange();
}

void SettingsDialog::updateCarrierRange() {
	Settings s = settings();
	int value = carrier->value();
	carrier->setRange(s.min_carrier(), s.max_carrier());
	if (value < s.min_carrier() || value > s.max_carrier())
		value = 1500;
	carrier->setValue(value);
}

void SettingsDialog::fillPttPorts(const QString &keep) {
	auto method = static_cast<PttMethod>(ptt_method->currentData().toInt());
	ptt_port->clear();
	if (method == PttMethod::Cm108)
		ptt_port->addItem(tr("First CM108 device found"), QString());
	for (const PttPort &p : ptt_ports(method))
		ptt_port->addItem(QString::fromStdString(p.name), QString::fromStdString(p.id));
	if (method == PttMethod::None)
		return;
	int i = ptt_port->findData(keep);
	if (i < 0 && !keep.isEmpty()) {
		// Keep a remembered but currently unplugged port selectable.
		ptt_port->addItem(tr("%1 (not connected)").arg(keep), keep);
		i = ptt_port->count() - 1;
	}
	ptt_port->setCurrentIndex(std::max(0, i));
}

void SettingsDialog::fillGpsPorts(const QString &keep) {
	gps_port->clear();
	gps_port->addItem(GpsSource::systemLocationAvailable() ? tr("This computer's location")
														   : tr("None (this build cannot use the computer's location)"),
		QString());
	for (const auto &p : ptt_ports(PttMethod::SerialRts))
		gps_port->addItem(QString::fromStdString(p.name), QString::fromStdString(p.id));
	int i = gps_port->findData(keep);
	if (i < 0 && !keep.isEmpty()) {
		gps_port->addItem(tr("%1 (not connected)").arg(keep), keep);
		i = gps_port->count() - 1;
	}
	gps_port->setCurrentIndex(std::max(0, i));
}

QString SettingsDialog::gpsPort() const {
	// As for PTT: typed text that matches no entry is taken as a path.
	int i = gps_port->currentIndex();
	if (i >= 0 && gps_port->itemText(i) == gps_port->currentText())
		return gps_port->itemData(i).toString();
	return gps_port->currentText().trimmed();
}

QString SettingsDialog::pttPort() const {
	// The field is editable for ports that aren't listed, such as a
	// symlink; typed text that matches no entry is taken as a path.
	QString text = ptt_port->currentText().trimmed();
	int i = ptt_port->currentIndex();
	if (i >= 0 && ptt_port->itemText(i) == ptt_port->currentText())
		return ptt_port->itemData(i).toString();
	return text;
}

Settings SettingsDialog::settings() const {
	Settings s = base;
	s.call_sign = call_sign->text().trimmed().toUpper();
	s.output.device = out_device->currentData().toString();
	s.output.rate = out_rate->currentData().toInt();
	s.output.channel = static_cast<Channel>(out_channel->currentData().toInt());
	s.ultrasonic = ultrasonic->isChecked();
	s.carrier_frequency = carrier->value() - carrier->value() % 50;
	s.noise_symbols = noise->currentData().toInt();
	s.fancy_header = fancy->isChecked();
	s.keep_awake = keep_awake->isChecked();
	s.call_alert = call_alert->isChecked();
	s.debug_mode = debug_mode->isChecked();
	s.recording = static_cast<Recording>(recording->currentData().toInt());
	s.recording_limits.max_files = max_recordings->value();
	s.recording_limits.max_megabytes = max_megabytes->value();
	s.alert_device = alert_device->currentData().toString();
	s.input.device = in_device->currentData().toString();
	s.input.rate = in_rate->currentData().toInt();
	s.input.channel = static_cast<Channel>(in_channel->currentData().toInt());
	s.ptt.method = static_cast<PttMethod>(ptt_method->currentData().toInt());
	s.ptt.port = s.ptt.method == PttMethod::None ? base.ptt.port : pttPort();
	s.ptt.gpio = ptt_gpio->value();
	s.ptt.lead_ms = ptt_lead->value();
	s.ptt.tail_ms = ptt_tail->value();
	s.gps.port = gpsPort();
	s.gps.baud = gps_baud->currentData().toInt();
	s.my_grid = my_grid->text();
	s.band_plan = BandPlan::US; // the only plan offered for now
	s.appearance = static_cast<Appearance>(appearance->currentData().toInt());
	s.adif_log_messages = adif_log_messages->isChecked();
	s.adif_path = adif_path->text().trimmed();
	s.message_log_path = message_log_path->text().trimmed();
	s.adif_log_sent = adif_log_sent->isChecked();
	s.radio_freq_mhz = radio_freq->value();
	return s;
}

}
