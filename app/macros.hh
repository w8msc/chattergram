/*
Programmable macro buttons

A macro is a label and a text with tags in angle brackets. Text tags are
replaced when the macro runs; action tags control what happens afterwards:

	<MYCALL>  own call sign            <CALL>  the other station's call sign
	<MYGRID>  own locator as set       <MYGRID4> own locator, 4 characters
	<TIME>    local time HH:MM         <UTC>   UTC time HH:MMZ
	<DATE>    local date YYYY-MM-DD    <UDATE> UTC date YYYY-MM-DD
	<RXMSG>   last received message
	<TX>      transmit the transmit pane right away
	<PING>    send a ping
	<CLEAR>   clear the transmit pane before inserting

Unknown tags are left as typed.
*/

#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

#include "settings.hh"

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
	QDateTime now = QDateTime::currentDateTime();
};

struct MacroResult {
	QString text;        // to insert into the transmit pane
	bool transmit = false;
	bool ping = false;
	bool clear = false;
	QStringList missing; // tags that expanded to nothing, e.g. CALL with no station
};

MacroResult expand_macro(const QString &text, const MacroContext &ctx);

struct MacroTag {
	const char *tag;
	const char *description;
};

const QList<MacroTag> &macro_tags();

// Each radio service has its own macros, stored under "macros" (ham, as
// before services existed), "gmrsMacros" and "frsMacros".
QList<Macro> load_macros(RadioService service);

void save_macros(const QList<Macro> &macros, RadioService service);

// Ham: CQ, reports with grid and 73. GMRS and FRS: plain-language calls.
QList<Macro> default_macros(RadioService service = RadioService::Ham);

}
