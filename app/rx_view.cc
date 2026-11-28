/*
Receive pane: running log of received and sent messages, oldest at the top
*/

#include "rx_view.hh"

#include <QContextMenuEvent>
#include <QFontDatabase>
#include <QMenu>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QRegularExpression>
#include <QUrl>

#include "adif.hh"
#include "modem.hh"

namespace orthogram {

namespace {

bool dark(const QPalette &p) {
	return p.color(QPalette::Base).lightness() < 128;
}

QColor sent_color(const QPalette &p) {
	return dark(p) ? QColor(0xff, 0x7b, 0x6b) : QColor(0xc0, 0x2a, 0x1c);
}

QColor muted_color(const QPalette &p) {
	QColor c = p.color(QPalette::Text);
	c.setAlphaF(0.55f);
	return c;
}

}

namespace {

// Drop punctuation that word selection or the user may have picked up.
// Only punctuation goes; letters of any script stay so that later checks
// reject words like "Łódź" instead of trimming them into something valid.
QString trim_punctuation(const QString &text) {
	QString t = text.trimmed();
	auto is_alnum = [](QChar c) { return c.isLetterOrNumber(); };
	while (!t.isEmpty() && !is_alnum(t.front()))
		t.remove(0, 1);
	while (!t.isEmpty() && !is_alnum(t.back()))
		t.chop(1);
	return t;
}

}

QString call_sign_from_text(const QString &text) {
	QString t = trim_punctuation(text).toUpper();
	if (t.contains(' ') || !validate_call_sign(t.toStdString()).empty())
		return {};
	// A bare number such as "59" or "73" is a report or greeting, not a call.
	bool letter = false;
	for (QChar c : t)
		letter |= c.isLetter();
	return letter ? t : QString();
}

QString grid_from_text(const QString &text) {
	QString t = trim_punctuation(text);
	if (!valid_gridsquare(t.toStdString()))
		return {};
	return t.left(2).toUpper() + t.mid(2, 2) + t.mid(4, 2).toLower() + t.mid(6);
}

QString rst_from_text(const QString &text) {
	// Trim only punctuation (so "59dB" and "JO62" are rejected, not cut
	// down to a number), but keep a leading sign.
	QString t = text.trimmed();
	while (!t.isEmpty() && !t.back().isLetterOrNumber())
		t.chop(1);
	while (!t.isEmpty() && !t.front().isLetterOrNumber() && t.front() != '-' && t.front() != '+')
		t.remove(0, 1);
	static const QRegularExpression report("^[-+]?[0-9]{1,3}$");
	return report.match(t).hasMatch() ? t : QString();
}

RxView::RxView(QWidget *parent) : QTextEdit(parent) {
	setReadOnly(true);
	setUndoRedoEnabled(false);
	setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
	viewport()->setMouseTracking(true);
	QFont f = font();
	f.setStyleHint(QFont::Monospace);
	f.setFamily(QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
	setFont(f);
}

void RxView::setEntries(const QList<LogEntry> &list) {
	entries = list;
	rebuild();
}

void RxView::append(const LogEntry &entry) {
	entries.append(entry);
	if (entries.size() > kMaxLogEntries) {
		entries.removeFirst();
		rebuild();
		return;
	}
	QScrollBar *bar = verticalScrollBar();
	bool at_bottom = bar->value() >= bar->maximum() - 4;
	render(entry);
	if (at_bottom)
		bar->setValue(bar->maximum());
}

void RxView::clearAll() {
	entries.clear();
	rebuild();
}

void RxView::rebuild() {
	clear();
	for (const LogEntry &e : entries)
		render(e);
	verticalScrollBar()->setValue(verticalScrollBar()->maximum());
}

void RxView::render(const LogEntry &e) {
	QTextCursor c(document());
	c.movePosition(QTextCursor::End);
	if (!document()->isEmpty())
		c.insertBlock();
	QTextBlockFormat block;
	block.setTopMargin(document()->isEmpty() ? 0 : 6);
	c.setBlockFormat(block);

	QTextCharFormat header;
	header.setForeground(muted_color(palette()));
	QFont small = font();
	small.setPointSizeF(small.pointSizeF() * 0.85);
	header.setFont(small);
	c.insertText(e.time.toString("yyyy-MM-dd HH:mm:ss") + "  ", header);

	if (!e.call.isEmpty()) {
		QTextCharFormat link = header;
		link.setAnchor(true);
		link.setAnchorHref("call:" + e.call);
		link.setFontWeight(QFont::Bold);
		link.setForeground(e.kind == LogEntry::Kind::Sent ? sent_color(palette()) : palette().color(QPalette::Link));
		c.insertText(e.call, link);
		c.insertText("  ", header);
	}
	c.insertText(e.info, header);

	if (!e.text.isEmpty()) {
		QTextCharFormat body;
		body.setFont(font());
		body.setForeground(e.kind == LogEntry::Kind::Sent ? sent_color(palette()) : palette().color(QPalette::Text));
		c.insertBlock(QTextBlockFormat());
		c.insertText(e.text, body);
	}
}

void RxView::mouseReleaseEvent(QMouseEvent *event) {
	QTextEdit::mouseReleaseEvent(event);
	if (event->button() != Qt::LeftButton || textCursor().hasSelection())
		return;
	QString href = anchorAt(event->pos());
	if (href.startsWith("call:"))
		emit callClicked(href.mid(5));
}

void RxView::mouseMoveEvent(QMouseEvent *event) {
	QTextEdit::mouseMoveEvent(event);
	bool link = anchorAt(event->pos()).startsWith("call:");
	viewport()->setCursor(link ? Qt::PointingHandCursor : Qt::IBeamCursor);
}

void RxView::contextMenuEvent(QContextMenuEvent *event) {
	QMenu *menu = createStandardContextMenu(event->pos());
	QString selected = textCursor().selectedText();
	// QTextEdit uses U+2029 between paragraphs in selectedText().
	selected.replace(QChar(0x2029), '\n');
	// Offer the selected word (e.g. double-clicked in a message) or the
	// call sign link under the mouse as the other station, at the top.
	QString call = call_sign_from_text(selected);
	QString href = anchorAt(event->pos());
	if (call.isEmpty() && href.startsWith("call:"))
		call = href.mid(5);
	// Offer the selection for the QSO fields too: their grid and reports.
	QString grid = grid_from_text(selected);
	QString rst = rst_from_text(selected);
	QList<QAction *> uses;
	auto use = [&](const QString &label, auto &&emit_it) {
		auto *a = new QAction(label, menu);
		connect(a, &QAction::triggered, this, emit_it);
		uses.append(a);
	};
	if (!call.isEmpty())
		use(tr("Use %1 as Other Station").arg(call), [this, call] { emit callClicked(call); });
	if (!grid.isEmpty())
		use(tr("Use %1 as Their Grid").arg(grid), [this, grid] { emit gridSelected(grid); });
	if (!rst.isEmpty()) {
		use(tr("Use %1 as RST Received").arg(rst), [this, rst] { emit rstReceivedSelected(rst); });
		use(tr("Use %1 as RST Sent").arg(rst), [this, rst] { emit rstSentSelected(rst); });
	}
	if (!uses.isEmpty()) {
		QAction *first = menu->actions().isEmpty() ? nullptr : menu->actions().first();
		menu->insertActions(first, uses);
		menu->insertSeparator(first);
	}
	menu->addSeparator();
	QAction *copy = menu->addAction(tr("Copy Selection to Transmit Pane"), this, [this, selected] {
		emit copyToTransmit(selected);
	});
	copy->setEnabled(!selected.isEmpty());
	menu->exec(event->globalPos());
	delete menu;
}

void RxView::changeEvent(QEvent *event) {
	QTextEdit::changeEvent(event);
	if (event->type() == QEvent::PaletteChange)
		rebuild();
}

}
