/*
Light / dark mode preference and the fixed-width font
*/

#include "appearance.hh"

#include <QApplication>
#include <QFontDatabase>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>

namespace chattergram {

namespace {

QPalette fusion_dark() {
	QPalette p;
	const QColor window(0x35, 0x35, 0x35), base(0x24, 0x24, 0x24), text(0xe8, 0xe8, 0xe8);
	const QColor disabled(0x80, 0x80, 0x80), accent(0x3d, 0x8e, 0xe0);
	p.setColor(QPalette::Window, window);
	p.setColor(QPalette::WindowText, text);
	p.setColor(QPalette::Base, base);
	p.setColor(QPalette::AlternateBase, QColor(0x2e, 0x2e, 0x2e));
	p.setColor(QPalette::ToolTipBase, QColor(0x40, 0x40, 0x40));
	p.setColor(QPalette::ToolTipText, text);
	p.setColor(QPalette::PlaceholderText, disabled);
	p.setColor(QPalette::Text, text);
	p.setColor(QPalette::Button, window);
	p.setColor(QPalette::ButtonText, text);
	p.setColor(QPalette::BrightText, QColor(0xff, 0x55, 0x55));
	p.setColor(QPalette::Link, QColor(0x6c, 0xb4, 0xff));
	p.setColor(QPalette::Highlight, accent);
	p.setColor(QPalette::HighlightedText, Qt::white);
	for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
		p.setColor(QPalette::Disabled, role, disabled);
	return p;
}

// What the application looked like before we changed anything, so that
// "Same as system" can restore it.
struct Original {
	bool saved = false;
	bool fallback = false; // Fusion + our palette currently in use
	QString style;
	QPalette palette;
};

Original &original() {
	static Original o;
	return o;
}

}

void apply_appearance(Appearance appearance) {
	Original &o = original();
	if (!o.saved) {
		o.style = QApplication::style()->name();
		o.palette = QApplication::palette();
		o.saved = true;
	}

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
	Qt::ColorScheme want = Qt::ColorScheme::Unknown;
	if (appearance == Appearance::Light)
		want = Qt::ColorScheme::Light;
	else if (appearance == Appearance::Dark)
		want = Qt::ColorScheme::Dark;
	QGuiApplication::styleHints()->setColorScheme(want);
	bool honoured = want == Qt::ColorScheme::Unknown || QGuiApplication::styleHints()->colorScheme() == want;
#else
	// Before Qt 6.8 an application cannot ask for a colour scheme.
	bool honoured = appearance != Appearance::Light && appearance != Appearance::Dark;
#endif

	// The native macOS platform always honours the request (possibly a
	// moment later); never replace the native style there.
	if (QGuiApplication::platformName() == "cocoa")
		honoured = true;

	if (honoured) {
		if (o.fallback) {
			QApplication::setStyle(QStyleFactory::create(o.style));
			QApplication::setPalette(o.palette);
			o.fallback = false;
		}
		return;
	}
	o.fallback = true;
	QApplication::setStyle(QStyleFactory::create("Fusion"));
	QApplication::setPalette(appearance == Appearance::Dark ? fusion_dark() : QApplication::style()->standardPalette());
}

QFont fixed_width_font(QFont base) {
	base.setStyleHint(QFont::Monospace);
	base.setFamily(QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
	return base;
}

}
