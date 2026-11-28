/*
Preferences: call sign, transmit, receive and repeater settings
*/

#pragma once

#include <QDialog>
#include <QStringList>

#include "settings.hh"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QGroupBox;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace chattergram {

class SettingsDialog : public QDialog {
	Q_OBJECT

public:
	SettingsDialog(const Settings &settings, const QStringList &inputs, const QStringList &outputs,
		const QString &backend, QWidget *parent = nullptr);

	Settings settings() const;

private:
	void updateCarrierRange();

	// Refills the port list for the chosen PTT method, keeping `keep` selected.
	void fillPttPorts(const QString &keep);

	QString pttPort() const;

	Settings base;
	// Each service has its own call sign; the field shows the one of
	// `shown_service`, and edits to the others are kept here until OK.
	Settings calls;
	RadioService shown_service;
	QComboBox *service;
	QFormLayout *station_form;
	QGroupBox *adif_box;
	QLineEdit *call_sign;
	QLabel *station_hint;
	QComboBox *out_device, *out_rate, *out_channel, *noise;
	QComboBox *band_plan;
	QComboBox *appearance;
	QSpinBox *carrier;
	QCheckBox *ultrasonic, *fancy;
	QComboBox *in_device, *in_rate, *in_channel;
	QComboBox *ptt_method, *ptt_port;
	QSpinBox *ptt_gpio, *ptt_lead, *ptt_tail;
	QCheckBox *repeater;
	QComboBox *repeater_delay, *repeater_debounce;
	QCheckBox *adif_log_messages, *adif_log_sent;
	QLineEdit *adif_path, *my_grid, *message_log_path;
	QDoubleSpinBox *radio_freq;
};

}
