/*
Programmable macro buttons
*/

#include "macros.hh"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QSettings>

namespace chattergram {

const QList<MacroTag> &macro_tags() {
	static const QList<MacroTag> tags = {
		{"<MYCALL>", QT_TRANSLATE_NOOP("Macro", "Your call sign")},
		{"<CALL>", QT_TRANSLATE_NOOP("Macro", "Other station's call sign")},
		{"<MYGRID>", QT_TRANSLATE_NOOP("Macro", "Your grid square as set in Settings, e.g. FN31pr")},
		{"<MYGRID4>", QT_TRANSLATE_NOOP("Macro", "Your grid square, first 4 characters, e.g. FN31")},
		{"<TIME>", QT_TRANSLATE_NOOP("Macro", "Local time, HH:MM")},
		{"<UTC>", QT_TRANSLATE_NOOP("Macro", "UTC time, HH:MMZ")},
		{"<DATE>", QT_TRANSLATE_NOOP("Macro", "Local date, YYYY-MM-DD")},
		{"<UDATE>", QT_TRANSLATE_NOOP("Macro", "UTC date, YYYY-MM-DD")},
		{"<RXMSG>", QT_TRANSLATE_NOOP("Macro", "Last received message")},
		{"<CLEAR>", QT_TRANSLATE_NOOP("Macro", "Clear the transmit pane first")},
		{"<TX>", QT_TRANSLATE_NOOP("Macro", "Transmit right away")},
		{"<PING>", QT_TRANSLATE_NOOP("Macro", "Send a ping")},
	};
	return tags;
}

MacroResult expand_macro(const QString &text, const MacroContext &ctx) {
	MacroResult r;
	static const QRegularExpression tag("<([A-Za-z]+[0-9]?)>");
	QString out;
	qsizetype last = 0;
	auto it = tag.globalMatch(text);
	while (it.hasNext()) {
		auto m = it.next();
		out += text.mid(last, m.capturedStart() - last);
		last = m.capturedEnd();
		QString name = m.captured(1).toUpper();
		QString value;
		bool known = true;
		auto need = [&](const QString &v) {
			if (v.isEmpty())
				r.missing << name;
			return v;
		};
		if (name == "MYCALL")
			value = need(ctx.my_call);
		else if (name == "CALL")
			value = need(ctx.their_call);
		else if (name == "MYGRID")
			value = need(ctx.my_grid);
		else if (name == "MYGRID4")
			value = need(ctx.my_grid.left(4));
		else if (name == "TIME")
			value = ctx.now.toString("HH:mm");
		else if (name == "UTC")
			value = ctx.now.toUTC().toString("HH:mm") + "Z";
		else if (name == "DATE")
			value = ctx.now.toString("yyyy-MM-dd");
		else if (name == "UDATE")
			value = ctx.now.toUTC().toString("yyyy-MM-dd");
		else if (name == "RXMSG")
			value = need(ctx.last_message);
		else if (name == "TX")
			r.transmit = true;
		else if (name == "PING")
			r.ping = true;
		else if (name == "CLEAR")
			r.clear = true;
		else
			known = false;
		out += known ? value : m.captured(0);
	}
	out += text.mid(last);
	r.text = out;
	return r;
}

namespace {

QString macro_key(RadioService service) {
	switch (service) {
		case RadioService::GMRS: return "gmrsMacros";
		case RadioService::FRS: return "frsMacros";
		case RadioService::Ham: break;
	}
	return "macros";
}

}

QList<Macro> default_macros(RadioService service) {
	QList<Macro> m;
	if (service == RadioService::Ham) {
		m = {
			{"CQ", "CQ CQ CQ de <MYCALL> <MYCALL> pse k<TX>"},
			{"Answer", "<CALL> de <MYCALL> "},
			{"Report", "<CALL> de <MYCALL>: copied you fine at <UTC>, grid <MYGRID4>. "},
			{"73", "<CALL> de <MYCALL>: thanks, 73!<TX>"},
			{"Ping", "<PING>"},
			{"QRZ?", "QRZ? de <MYCALL> k<TX>"},
		};
	} else {
		m = {
			{"Calling", "Anyone on frequency? This is <MYCALL><TX>"},
			{"Answer", "<CALL>, this is <MYCALL>. "},
			{"Time", "<CALL>, this is <MYCALL>: it is <TIME> here. "},
			{"Thanks", "<CALL>, this is <MYCALL>: thanks, clear.<TX>"},
			{"Ping", "<PING>"},
			{"Again?", "<CALL>, say again please.<TX>"},
		};
	}
	while (m.size() < kMacroCount)
		m.append(Macro{});
	return m;
}

QList<Macro> load_macros(RadioService service) {
	QSettings s;
	QString key = macro_key(service);
	if (!s.contains(key + "/size"))
		return default_macros(service);
	QList<Macro> m;
	int n = s.beginReadArray(key);
	for (int i = 0; i < n && i < kMacroCount; ++i) {
		s.setArrayIndex(i);
		m.append(Macro{s.value("label").toString(), s.value("text").toString()});
	}
	s.endArray();
	while (m.size() < kMacroCount)
		m.append(Macro{});
	return m;
}

void save_macros(const QList<Macro> &macros, RadioService service) {
	QSettings s;
	s.beginWriteArray(macro_key(service), macros.size());
	for (int i = 0; i < macros.size(); ++i) {
		s.setArrayIndex(i);
		s.setValue("label", macros[i].label);
		s.setValue("text", macros[i].text);
	}
	s.endArray();
}

}
