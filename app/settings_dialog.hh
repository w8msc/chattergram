/*
Preferences: call sign, transmit, receive and PTT settings
*/

#pragma once

#include <QDialog>
#include <QStringList>

#include "settings.hh"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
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

	// Refills the GPS source list: the computer's location, then the serial
	// ports, keeping `keep` selected.
	void fillGpsPorts(const QString &keep);

	QString gpsPort() const;

	Settings base;
	QLineEdit *call_sign;
	QLabel *station_hint;
	QComboBox *out_device, *out_rate, *out_channel, *noise;
	QComboBox *band_plan;
	QComboBox *appearance;
	QSpinBox *carrier;
	QCheckBox *ultrasonic, *fancy, *keep_awake, *call_alert, *debug_mode;
	QComboBox *recording;
	QSpinBox *max_recordings, *max_megabytes;
	QComboBox *alert_device;
	QLabel *alert_note;
	QComboBox *in_device, *in_rate, *in_channel;
	QComboBox *ptt_method, *ptt_port;
	QSpinBox *ptt_gpio, *ptt_lead, *ptt_tail;
	QComboBox *gps_port, *gps_baud;
	QCheckBox *adif_log_messages, *adif_log_sent;
	QLineEdit *adif_path, *my_grid, *message_log_path;
	QDoubleSpinBox *radio_freq;
};

}
