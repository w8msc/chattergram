/*
Preferences: call sign, transmit, receive and repeater settings
*/

#include "settings_dialog.hh"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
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
#include <QTabWidget>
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
	QVBoxLayout *repeater_page = page(tr("Repeater"));
	QVBoxLayout *appearance_page = page(tr("Appearance"));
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
	call_sign->setValidator(new QRegularExpressionValidator(QRegularExpression("[A-Za-z0-9 ]{0,9}"), call_sign));
	call_sign->setPlaceholderText(tr("Up to 9 letters and digits"));
	station_form->addRow(tr("Call sign:"), call_sign);
	my_grid = new QLineEdit(s.my_grid, station);
	my_grid->setValidator(new QRegularExpressionValidator(
		QRegularExpression("([A-Ra-r]{2}([0-9]{2}([A-Xa-x]{2}([0-9]{2})?)?)?)?"), my_grid));
	my_grid->setPlaceholderText(tr("optional, e.g. JO62qm"));
	station_form->addRow(tr("Grid square:"), my_grid);
	band_plan = new QComboBox(station);
	for (BandPlan p : {BandPlan::US, BandPlan::IARU_R1})
		band_plan->addItem(QString::fromLatin1(band_plan_name(p)), static_cast<int>(p));
	band_plan->setCurrentIndex(band_plan->findData(static_cast<int>(s.band_plan)));
	band_plan->setToolTip(tr("Decides which bands and frequency presets the main window offers."));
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
	audio_page->addWidget(rx);

	auto *rep = new QGroupBox(tr("Repeater"), this);
	auto *rep_form = new QFormLayout(rep);
	repeater = new QCheckBox(tr("Retransmit every received message"), rep);
	repeater->setChecked(s.repeater);
	rep_form->addRow(QString(), repeater);
	repeater_delay = choice_combo({{tr("No delay"), 0}, {tr("1 second"), 1}, {tr("2 seconds"), 2},
		{tr("4 seconds"), 4}, {tr("8 seconds"), 8}}, s.repeater_delay, rep);
	rep_form->addRow(tr("Delay:"), repeater_delay);
	repeater_debounce = choice_combo({{tr("Allow bouncing"), 0}, {tr("¼ minute"), 15}, {tr("½ minute"), 30},
		{tr("1 minute"), 60}, {tr("2 minutes"), 120}}, s.repeater_debounce, rep);
	repeater_debounce->setToolTip(tr("Ignore identical messages heard again within this time."));
	rep_form->addRow(tr("Debounce:"), repeater_debounce);
	auto toggle = [this](bool on) {
		repeater_delay->setEnabled(on);
		repeater_debounce->setEnabled(on);
	};
	connect(repeater, &QCheckBox::toggled, this, toggle);
	toggle(s.repeater);
	repeater_page->addWidget(rep);
	repeater_page->addStretch(1);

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
		QString f = QFileDialog::getSaveFileName(this, tr("ADIF Log File"), current, tr("ADIF files (*.adif *.adi)"),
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
	auto validate = [this, buttons] {
		bool ok = validate_call_sign(call_sign->text().toStdString()).empty();
		ok &= my_grid->text().isEmpty() || valid_gridsquare(my_grid->text().toStdString());
		buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
	};
	connect(call_sign, &QLineEdit::textChanged, this, validate);
	connect(my_grid, &QLineEdit::textChanged, this, validate);
	validate();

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

Settings SettingsDialog::settings() const {
	Settings s = base;
	s.call_sign = call_sign->text().toUpper();
	s.output.device = out_device->currentData().toString();
	s.output.rate = out_rate->currentData().toInt();
	s.output.channel = static_cast<Channel>(out_channel->currentData().toInt());
	s.ultrasonic = ultrasonic->isChecked();
	s.carrier_frequency = carrier->value() - carrier->value() % 50;
	s.noise_symbols = noise->currentData().toInt();
	s.fancy_header = fancy->isChecked();
	s.input.device = in_device->currentData().toString();
	s.input.rate = in_rate->currentData().toInt();
	s.input.channel = static_cast<Channel>(in_channel->currentData().toInt());
	s.repeater = repeater->isChecked();
	s.repeater_delay = repeater_delay->currentData().toInt();
	s.repeater_debounce = repeater_debounce->currentData().toInt();
	s.my_grid = my_grid->text();
	s.band_plan = static_cast<BandPlan>(band_plan->currentData().toInt());
	s.appearance = static_cast<Appearance>(appearance->currentData().toInt());
	s.adif_log_messages = adif_log_messages->isChecked();
	s.adif_path = adif_path->text().trimmed();
	s.message_log_path = message_log_path->text().trimmed();
	s.adif_log_sent = adif_log_sent->isChecked();
	s.radio_freq_mhz = radio_freq->value();
	return s;
}

}
