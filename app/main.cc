/*
ChatterGram desktop entry point
*/

#include <QApplication>
#include <QIcon>
#include <QSettings>

#include "chattergram_version.h"
#include "main_window.hh"
#include "settings.hh"

int main(int argc, char **argv) {
	QApplication app(argc, argv);
	QApplication::setOrganizationName("ChatterGram");
	QApplication::setOrganizationDomain("chattergram.org");
	QApplication::setApplicationName("ChatterGram");
	QApplication::setApplicationDisplayName("ChatterGram");
	QApplication::setApplicationVersion(CHATTERGRAM_VERSION);
	QApplication::setWindowIcon(QIcon(":/chattergram.png"));
	// Used by Linux desktop environments to match the window to the .desktop file.
	QGuiApplication::setDesktopFileName("org.chattergram.ChatterGram");

	// Bring along settings and macros from OrthoGram, as this app was called
	// before, or else from the Rattlegram desktop build. Only the first store
	// found is copied, and only while ChatterGram has no settings of its own.
	QSettings orthogram(chattergram::orthogram_settings_organization(), "OrthoGram");
	if (!chattergram::migrate_settings(orthogram)) {
		QSettings legacy(chattergram::legacy_settings_organization(), "Rattlegram");
		chattergram::migrate_settings(legacy);
	}

	qRegisterMetaType<chattergram::Event>();
	qRegisterMetaType<chattergram::AudioSettings>();
	qRegisterMetaType<chattergram::EncoderSettings>();
	qRegisterMetaType<chattergram::PttSettings>();

	chattergram::MainWindow window;
	window.show();
	return app.exec();
}
