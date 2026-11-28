/*
Receive pane: running log of received and sent messages, oldest at the top

Call signs are links; clicking one selects that station for <CALL>.
*/

#pragma once

#include <QList>
#include <QTextEdit>

#include "settings.hh"

namespace orthogram {

// Turns selected text such as "dl1abc:" into a call sign ("DL1ABC"), or
// returns an empty string if it isn't one Rattlegram can carry.
QString call_sign_from_text(const QString &text);

// Selected text as a Maidenhead locator in the usual form ("jo62QM," ->
// "JO62qm"), or empty.
QString grid_from_text(const QString &text);

// Selected text as a signal report ("59", "599", "-12", "+05"), or empty.
QString rst_from_text(const QString &text);

class RxView : public QTextEdit {
	Q_OBJECT

public:
	explicit RxView(QWidget *parent = nullptr);

	void setEntries(const QList<LogEntry> &entries);

	void append(const LogEntry &entry);

	void clearAll();

signals:
	void callClicked(const QString &call);

	void copyToTransmit(const QString &text);

	void gridSelected(const QString &grid);

	void rstReceivedSelected(const QString &rst);

	void rstSentSelected(const QString &rst);

protected:
	void mouseReleaseEvent(QMouseEvent *event) override;

	void mouseMoveEvent(QMouseEvent *event) override;

	void contextMenuEvent(QContextMenuEvent *event) override;

	void changeEvent(QEvent *event) override;

private:
	void render(const LogEntry &entry);

	void rebuild();

	QList<LogEntry> entries;
};

}
