/*
The operator's responsibility notice (core/operator_notice) as a dialog
*/

#pragma once

#include <QDialog>
#include <QString>

namespace chattergram {

// The notice as HTML: intro, bulleted points, closing.
QString operator_notice_html();

class NoticeDialog : public QDialog {
	Q_OBJECT
public:
	// Confirm: Accept and Decline, as at first start. Review: Close only,
	// for rereading it from the Help menu.
	enum class Mode { Confirm, Review };

	explicit NoticeDialog(Mode mode, QWidget *parent = nullptr);
};

// At start: shows the notice unless its current version was accepted
// before, and saves the acceptance. False if the user declined (or closed
// the dialog), in which case the app quits.
bool confirm_operator_notice();

}
