/*
Programmable macro buttons

A macro is a label and a text with tags in angle brackets. Text tags are
replaced when the macro runs; action tags control what happens afterwards:

	<MYCALL>  own call sign            <CALL>  the other station's call sign
	<MYGRID>  own locator as set       <MYGRID4> own locator, 4 characters
	<TIME>    UTC time HH:MM           <UTC>   UTC time HH:MMZ
	<DATE>    UTC date YYYY-MM-DD      <UDATE> UTC date YYYY-MM-DD
	<RXMSG>   last received message
	<GPS>     current position, an NMEA 0183 GGA sentence (gps_source.hh)
	<TX>      transmit the transmit pane right away
	<PING>    send a ping
	<CLEAR>   clear the transmit pane before inserting
	<RESET_QSO> clear the QSO fields: call, grid, comment, date and times

Unknown tags are left as typed.
*/

#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace chattergram {

constexpr int kMacroCount = 12;

struct Macro {
	QString label;
	QString text;

	bool empty() const {
		return text.trimmed().isEmpty();
	}
};

struct MacroContext {
	QString my_call;
	QString my_grid;
	QString their_call;
	QString last_message;
	QString gps;         // GGA sentence of the current position, empty if none
	QDateTime now = QDateTime::currentDateTimeUtc();
};

struct MacroResult {
	QString text;        // to insert into the transmit pane
	bool transmit = false;
	bool ping = false;
	bool clear = false;
	bool reset_qso = false; // clear the QSO fields (after the text is expanded)
	QStringList missing; // tags that expanded to nothing, e.g. CALL with no station
};

MacroResult expand_macro(const QString &text, const MacroContext &ctx);

struct MacroTag {
	const char *tag;
	const char *description;
};

const QList<MacroTag> &macro_tags();

QList<Macro> load_macros();

void save_macros(const QList<Macro> &macros);

QList<Macro> default_macros();

}
