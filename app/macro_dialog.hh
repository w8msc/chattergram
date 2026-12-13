/*
Editor for one macro button
*/

#pragma once

#include <QDialog>

#include "macros.hh"

class QLabel;
class QLineEdit;
class QPlainTextEdit;

namespace chattergram {

class MacroDialog : public QDialog {
	Q_OBJECT

public:
	MacroDialog(int index, const Macro &macro, const MacroContext &ctx, QWidget *parent = nullptr);

	Macro macro() const;

private:
	void updatePreview();

	MacroContext ctx;
	QLineEdit *label;
	QPlainTextEdit *text;
	QLabel *preview;
	QLabel *notes;
};

}
