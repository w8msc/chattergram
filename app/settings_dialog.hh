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

	Settings base;
	QLineEdit *call_sign;
	QComboBox *out_device, *out_rate, *out_channel, *noise;
	QComboBox *band_plan;
	QComboBox *appearance;
	QSpinBox *carrier;
	QCheckBox *ultrasonic, *fancy;
	QComboBox *in_device, *in_rate, *in_channel;
	QCheckBox *repeater;
	QComboBox *repeater_delay, *repeater_debounce;
	QCheckBox *adif_log_messages, *adif_log_sent;
	QLineEdit *adif_path, *my_grid, *message_log_path;
	QDoubleSpinBox *radio_freq;
};

}
