/*
ChatterGram desktop entry point
*/

#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QSettings>
#include <QTemporaryDir>

#include <memory>

#include "chattergram_version.h"
#include "demo.hh"
#include "main_window.hh"
#include "notice_dialog.hh"
#include "operator_notice.hh"
#include "settings.hh"

namespace {

// --demo: a sample station and conversation for screenshots (core/demo).
// Settings go to a temporary folder, deleted on quit, so the user's own
// settings, logs and macros are neither used nor changed.
std::unique_ptr<QTemporaryDir> start_demo() {
	auto dir = std::make_unique<QTemporaryDir>();
	if (!dir->isValid())
		return nullptr;
	QSettings::setDefaultFormat(QSettings::IniFormat);
	QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir->path());
	const chattergram::DemoScene &d = chattergram::demo_scene();
	QSettings s;
	s.setValue("callSign", QString::fromStdString(d.my_call));
	s.setValue("adif/myGrid", QString::fromStdString(d.my_grid));
	s.setValue("adif/band", QString::fromStdString(d.band));
	s.setValue("adif/radioFrequency", d.freq_mhz);
	s.setValue("adif/path", QDir(dir->path()).filePath("chattergram.adif"));
	s.setValue("messageLog/path", QDir(dir->path()).filePath("chattergram-messages.txt"));
	s.setValue("noticeAccepted", chattergram::kOperatorNoticeVersion);
	return dir;
}

}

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

	const bool demo = QApplication::arguments().contains("--demo");
	std::unique_ptr<QTemporaryDir> demo_dir;
	if (demo && !(demo_dir = start_demo()))
		return 1;

	// The operator accepts responsibility before anything else; declining quits.
	if (!chattergram::confirm_operator_notice())
		return 0;

	chattergram::MainWindow window;
	if (demo)
		window.loadDemo();
	window.show();
	return app.exec();
}
