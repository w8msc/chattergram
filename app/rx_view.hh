/*
Receive pane: running log of received and sent messages, oldest at the top

A column on the left has one line for each message: time, call sign and
info. Clicking a call sign there selects that station for <CALL>.
*/

#pragma once

#include <QList>
#include <QTextEdit>

#include "settings.hh"

namespace chattergram {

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


	void append(const LogEntry &entry);

	void clearAll();

signals:
	void callClicked(const QString &call);

	void copyToTransmit(const QString &text);

	void gridSelected(const QString &grid);

	void rstReceivedSelected(const QString &rst);

	void rstSentSelected(const QString &rst);

protected:
	void resizeEvent(QResizeEvent *event) override;

	void contextMenuEvent(QContextMenuEvent *event) override;

	void changeEvent(QEvent *event) override;

private:
	class InfoColumn;

	// Adds entries[index] to the end of the document.
	void render(int index);

	void placeInfo();

	void showMenu(const QPoint &global_pos, const QString &clicked_call);

	void rebuild();

	InfoColumn *info;
	QList<LogEntry> entries;
};

}
