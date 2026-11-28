/*
OrthoGram desktop entry point
*/

#include <QApplication>
#include <QIcon>
#include <QSettings>

#include "main_window.hh"
#include "settings.hh"

int main(int argc, char **argv) {
	QApplication app(argc, argv);
	QApplication::setOrganizationName("OrthoGram");
	QApplication::setOrganizationDomain("orthogram.org");
	QApplication::setApplicationName("OrthoGram");
	QApplication::setApplicationDisplayName("OrthoGram");
	QApplication::setApplicationVersion(ORTHOGRAM_VERSION);
	QApplication::setWindowIcon(QIcon(":/orthogram.png"));
	// Used by Linux desktop environments to match the window to the .desktop file.
	QGuiApplication::setDesktopFileName("org.orthogram.OrthoGram");

	// Bring along settings, macros and log from the Rattlegram desktop build.
	QSettings legacy(orthogram::legacy_settings_organization(), "Rattlegram");
	orthogram::migrate_settings(legacy);

	qRegisterMetaType<orthogram::Event>();
	qRegisterMetaType<orthogram::AudioSettings>();
	qRegisterMetaType<orthogram::EncoderSettings>();

	orthogram::MainWindow window;
	window.show();
	return app.exec();
}
