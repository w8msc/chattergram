/*
ChatterGram desktop entry point
*/

#include <QApplication>
#include <QIcon>

#include "chattergram_version.h"
#include "main_window.hh"
#include "notice_dialog.hh"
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

	qRegisterMetaType<chattergram::Event>();
	qRegisterMetaType<chattergram::AudioSettings>();
	qRegisterMetaType<chattergram::EncoderSettings>();
	qRegisterMetaType<chattergram::PttSettings>();

	// The operator accepts responsibility before anything else; declining quits.
	if (!chattergram::confirm_operator_notice())
		return 0;

	chattergram::MainWindow window;
	window.show();
	return app.exec();
}
