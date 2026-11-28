/*
Main window: receive pane, transmit pane, macro buttons and waterfall
*/

#pragma once

#include <QDateTime>
#include <QList>
#include <QMainWindow>
#include <QThread>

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

signals:
	void configureInput(const chattergram::AudioSettings &input);

	void configureOutput(const chattergram::AudioSettings &output);

	void configurePtt(const chattergram::PttSettings &ptt);

	void transmit(const QByteArray &message, const QString &call_sign, const chattergram::EncoderSettings &settings);

	void abortTransmission();

	void setSpectrumEnabled(bool enabled, unsigned tint);

	void refreshDevices();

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
	};

	QWidget *createTransmitPane();

	// Bold caption above a pane, e.g. "Messages".
	static QLabel *sectionLabel(const QString &text, QWidget *parent);

	QWidget *createMacroBar();

	void createMenus();

	void startAudio();

	void applySettings(const Settings &next);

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

	void repeat(const Event &event);

	void setOtherStation(const QString &call);

	void openSettings();

	void clearReceivePane();

	void about();

	void setStatus(const QString &text, bool temporary = false);

	void log(LogEntry::Kind kind, const QString &call, const QString &info, const QString &text = QString());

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

	// Refill the FRS/GMRS channel dropdown for the current service.
	void rebuildChannelCombo();

	// Switch the radio service from the main window's dropdown.
	void setService(RadioService service);

	void updateTxIndicator();

	// Enables transmitting only once the radio service's requirements are
	// met, and shows QSO logging and bands only for ham.
	void updateTransmitLock();

	// False (with a status message) while transmitting is locked.
	bool canTransmit();

	Settings settings;
	QList<Macro> macros;
	QList<LogEntry> entries;
	QThread worker_thread;
	ModemWorker *worker;

	QSplitter *splitter;
	RxView *rx;
	QPlainTextEdit *tx;
	QLabel *budget;
	QLineEdit *other_call;
	QLabel *my_call;
	QLabel *band_label;
	QWidget *qso_box;
	QAction *log_qso_action, *show_adif_action;
	QComboBox *service_combo;
	QComboBox *channel_combo;
	QLabel *channel_label;
	QComboBox *band_combo;
	QComboBox *preset_combo;
	QLineEdit *qso_date, *qso_start, *qso_end;
	QLineEdit *qso_rst_sent, *qso_rst_rcvd, *qso_grid;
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
	int repeats_pending = 0;

	struct Repeated {
		QDateTime time;
		QString call;
		QByteArray payload;
	};
	QList<Repeated> repeated;
};

}
