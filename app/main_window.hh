/*
Main window: receive pane, transmit pane, macro buttons and waterfall
*/

#pragma once

#include <QDateTime>
#include <QList>
#include <QMainWindow>
#include <QThread>

#include <memory>

#include "audio_engine.hh"
#include "keep_awake.hh"
#include "gps_source.hh"
#include "macros.hh"
#include "modem_worker.hh"
#include "settings.hh"

class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QSplitter;
class QTimer;

namespace chattergram {

// Tidy what was typed into the QSO date and time fields: "20261128" ->
// "2026-11-28", "1430" -> "14:30:00", "143005" -> "14:30:05". Anything that
// doesn't have the right number of digits is returned unchanged, so Log QSO
// can point at it.
QString normalize_qso_date(const QString &text);
QString normalize_qso_time(const QString &text);

class RxView;
class SpectrumView;

class MainWindow : public QMainWindow {
	Q_OBJECT

public:
	explicit MainWindow(QWidget *parent = nullptr);

	~MainWindow() override;

	// Fills in the sample conversation of core/demo (--demo, for
	// screenshots). Call after the demo settings are in place.
	void loadDemo();

signals:
	void configureInput(const chattergram::AudioSettings &input);

	void configureOutput(const chattergram::AudioSettings &output);

	void configurePtt(const chattergram::PttSettings &ptt);

	void transmit(const QByteArray &message, const QString &call_sign, const chattergram::EncoderSettings &settings);

	void abortTransmission();

	void setSpectrumEnabled(bool enabled, unsigned tint);

	void refreshDevices();

	void setRecording(const QString &dir, int mode, int max_files, int max_megabytes);

protected:
	void closeEvent(QCloseEvent *event) override;

	void changeEvent(QEvent *event) override;

	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	// One queued transmission.
	struct Outgoing {
		QByteArray payload; // empty = ping
		QString call;       // call sign to transmit under
		QString info;       // log label
		int part = 1, parts = 1; // of a text split into several messages
	};

	QWidget *createTransmitPane();

	// Bold caption above a pane, e.g. "Messages".
	static QLabel *sectionLabel(const QString &text, QWidget *parent);

	QWidget *createMacroBar();

	void createMenus();

	void startAudio();

	void applySettings(const Settings &next);

	// Tells the worker what to record (Settings → Debugging).
	void applyRecording();

	void onEvent(const Event &event);

	void onTransmitting(bool active);

	void transmitPane();

	void queueText(const QString &text, const QString &call, const QString &info);

	void queuePing();

	void sendNext();

	void stopAll();

	void runMacro(int index);

	void editMacro(int index);

	void updateMacroButtons();

	MacroContext macroContext() const;

	void setOtherStation(const QString &call);

	void openSettings();

	void clearMessages();

	void about();

	void setStatus(const QString &text, bool temporary = false);

	// The call-sign ding, on settings.alert_device (never the radio).
	void playCallAlert();

	void log(LogEntry::Kind kind, const QString &call, const QString &info, const QString &text = QString(),
		int part = 1, int parts = 1);

	// Appends one ADIF record; their_call is the other station.
	void logAdif(const QString &their_call, const QString &comment);

	void updateBudget();

	QWidget *createQsoBar(QWidget *parent);

	// Fill date/start if empty and move the end time to now, called when a
	// message is exchanged with the other station.
	void touchQso();

	void logQso();

	void clearQso();

	// Refill the band and preset dropdowns from the band plan and settings.
	void rebuildBandCombo();

	void rebuildPresetCombo();

	// Shows the current frequency in the QSO row; the field can be edited
	// only while Manual Frequency is selected.
	void showFrequency();

	// Takes the frequency typed in the QSO row as the current one, with the
	// band it lies in. False if it is outside the amateur bands.
	bool useTypedFrequency();



	void updateTxIndicator();

	// Enables transmitting only once call sign and grid square are set.
	void updateTransmitLock();

	// False (with a status message) while transmitting is locked.
	bool canTransmit();

	Settings settings;
	QList<Macro> macros;
	// Position for <GPS>; runs only while a macro uses it.
	GpsSource *gps = nullptr;
	QList<LogEntry> entries;
	QThread worker_thread;
	ModemWorker *worker;

	QSplitter *splitter;
	RxView *rx;
	QPlainTextEdit *tx;
	QLabel *budget;
	QLineEdit *other_call;
	QLabel *my_call;
	QComboBox *band_combo;
	QComboBox *preset_combo;
	bool manual_frequency = false; // Manual Frequency selected in preset_combo
	QLineEdit *qso_date, *qso_start, *qso_end;
	QLineEdit *qso_grid, *qso_comment, *qso_freq;
	bool updating_combos = false;
	QLabel *tx_indicator;
	QPushButton *send_button, *ping_button;
	QAction *send_action, *ping_action;
	QList<QPushButton *> macro_buttons;
	QList<QAction *> macro_actions;
	QMenu *edit_macro_menu;
	SpectrumView *spectrum;
	QLabel *status;
	QTimer *status_timer;
	QTimer *gap_timer;
	QString persistent_status;
	QStringList input_devices, output_devices;
	QString backend;
	QString last_message;

	QList<Outgoing> queue;
	bool is_transmitting = false;
	KeepAwake keep_awake;
	std::unique_ptr<AudioEngine> alert_audio;  // opened on the first ding
	QTimer *alert_timer = nullptr;
	bool alert_skip_noted = false;
	QString missing_input;  // selected input device not connected, empty = fine
	bool demo = false;  // --demo: decoded signals are not added to the messages
};

}
