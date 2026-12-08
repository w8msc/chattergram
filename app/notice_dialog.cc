/*
The operator's responsibility notice as a dialog
*/

#include "notice_dialog.hh"

#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include "operator_notice.hh"
#include "settings.hh"

namespace chattergram {

namespace {

QString html(const std::string &s) {
	return QString::fromStdString(s).toHtmlEscaped();
}

}

QString operator_notice_html() {
	const OperatorNotice &n = operator_notice();
	QString text = "<p>" + html(n.intro) + "</p><ul>";
	for (const std::string &p : n.points)
		text += "<li>" + html(p) + "</li>";
	return text + "</ul><p>" + html(n.closing) + "</p>";
}

NoticeDialog::NoticeDialog(Mode mode, QWidget *parent) : QDialog(parent) {
	const OperatorNotice &n = operator_notice();
	setWindowTitle(QString::fromStdString(n.title));

	auto *title = new QLabel("<h3>" + html(n.title) + "</h3>");
	auto *body = new QLabel(operator_notice_html());
	body->setWordWrap(true);
	body->setTextFormat(Qt::RichText);
	body->setMinimumWidth(420);

	auto *buttons = new QDialogButtonBox;
	if (mode == Mode::Confirm) {
		QPushButton *accept = buttons->addButton(tr("&Accept"), QDialogButtonBox::AcceptRole);
		buttons->addButton(tr("&Decline"), QDialogButtonBox::RejectRole);
		accept->setDefault(true);
	} else {
		buttons->addButton(QDialogButtonBox::Close);
	}
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	auto *layout = new QVBoxLayout(this);
	layout->addWidget(title);
	layout->addWidget(body);
	layout->addWidget(buttons);
}

bool confirm_operator_notice() {
	if (accepted_notice_version() >= kOperatorNoticeVersion)
		return true;
	NoticeDialog dialog(NoticeDialog::Mode::Confirm);
	if (dialog.exec() != QDialog::Accepted)
		return false;
	set_accepted_notice_version(kOperatorNoticeVersion);
	return true;
}

}
