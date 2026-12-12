/*
Receive pane: running log of received and sent messages, oldest at the top
*/

#include "rx_view.hh"

#include <QAbstractTextDocumentLayout>
#include <QContextMenuEvent>
#include <QFontDatabase>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextLayout>
#include <QRegularExpression>

#include <algorithm>

#include "adif.hh"
#include "modem.hh"

namespace chattergram {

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

namespace {

// Without the date, to leave the width to the messages: the pane holds this
// session only, and the message log has the date.
QString time_text(const LogEntry &e) {
	return e.time.toUTC().toString("HH:mm:ss") + "Z";
}

// What follows the call sign. An entry without a message ("Received ping")
// shows its info in place of the message instead.
QString side_info(const LogEntry &e) {
	if (e.text.isEmpty())
		return {};
	if (e.kind != LogEntry::Kind::Sent)
		return e.info;
	return e.parts > 1 ? RxView::tr("Sent %1/%2").arg(e.part).arg(e.parts) : RxView::tr("Sent");
}

}

// Column left of the messages with one line for each, level with the
// message's first line: time, call sign and info. It is not part of the
// text, so nothing comes between messages (ASCII art stays in one piece) and
// they are selected without it.
class RxView::InfoColumn : public QWidget {
public:
	explicit InfoColumn(RxView *view) : QWidget(view), view(view) {
		setObjectName("messageInfo");
		setMouseTracking(true);
		setAutoFillBackground(true);
		setBackgroundRole(QPalette::Base);
	}

	void reset() {
		call_width = info_width = 0;
	}

	// Widens the column for this message.
	void fit(const LogEntry &e) {
		call_width = std::max(call_width, QFontMetrics(callFont()).horizontalAdvance(e.call));
		info_width = std::max(info_width, QFontMetrics(infoFont()).horizontalAdvance(side_info(e)));
	}

	int wantedWidth() const {
		if (view->entries.isEmpty())
			return 0;
		return info_width ? infoX() + info_width + kGap : infoX();
	}

protected:
	void paintEvent(QPaintEvent *) override {
		QPainter p(this);
		const QPalette &pal = view->palette();
		forEachVisible([&](const LogEntry &e, qreal baseline) {
			p.setFont(infoFont());
			p.setPen(muted_color(pal));
			p.drawText(QPointF(kMargin, baseline), time_text(e));
			p.drawText(QPointF(infoX(), baseline), side_info(e));
			p.setFont(callFont());
			p.setPen(e.kind == LogEntry::Kind::Sent ? sent_color(pal) : pal.color(QPalette::Link));
			p.drawText(QPointF(callX(), baseline), e.call);
		});
	}

	// Accepted so that a click here doesn't reach the text as a selection.
	void mousePressEvent(QMouseEvent *event) override {
		event->accept();
	}

	void mouseReleaseEvent(QMouseEvent *event) override {
		QString call = callAt(event->pos());
		if (event->button() == Qt::LeftButton && !call.isEmpty())
			emit view->callClicked(call);
	}

	void mouseMoveEvent(QMouseEvent *event) override {
		setCursor(callAt(event->pos()).isEmpty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
	}

	void contextMenuEvent(QContextMenuEvent *event) override {
		view->showMenu(event->globalPos(), callAt(event->pos()));
	}

private:
	static constexpr int kMargin = 4, kGap = 10;

	QFont infoFont() const {
		QFont f = view->font();
		f.setPointSizeF(f.pointSizeF() * 0.85);
		return f;
	}

	QFont callFont() const {
		QFont f = infoFont();
		f.setBold(true);
		return f;
	}

	int callX() const {
		return kMargin + QFontMetrics(infoFont()).horizontalAdvance("00:00:00Z") + kGap;
	}

	// The info lines up after the widest call sign.
	int infoX() const {
		return call_width ? callX() + call_width + kGap : callX();
	}

	// Calls f(message, baseline of its first line), in this widget's
	// coordinates, for each message whose first line may be in view.
	template <typename F>
	void forEachVisible(F f) const {
		const int scroll = view->verticalScrollBar()->value();
		auto *layout = view->document()->documentLayout();
		for (QTextBlock b = view->document()->begin(); b.isValid(); b = b.next()) {
			QRectF block = layout->blockBoundingRect(b);
			if (block.top() - scroll > height())
				break;
			int i = b.userState();
			if (i < 0 || i >= view->entries.size() || b.layout()->lineCount() == 0)
				continue;
			QTextLine line = b.layout()->lineAt(0);
			qreal baseline = b.layout()->position().y() + line.y() + line.ascent() - scroll;
			if (baseline + line.height() >= 0)
				f(view->entries[i], baseline);
		}
	}

	QString callAt(const QPoint &pos) const {
		const QFontMetrics fm(callFont());
		QString found;
		forEachVisible([&](const LogEntry &e, qreal baseline) {
			if (pos.y() >= baseline - fm.ascent() && pos.y() <= baseline + fm.descent() &&
					pos.x() >= callX() && pos.x() < callX() + fm.horizontalAdvance(e.call))
				found = e.call;
		});
		return found;
	}

	RxView *view;
	int call_width = 0, info_width = 0;
};

RxView::RxView(QWidget *parent) : QTextEdit(parent), info(new InfoColumn(this)) {
	setReadOnly(true);
	setUndoRedoEnabled(false);
	setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
	QFont f = font();
	f.setStyleHint(QFont::Monospace);
	f.setFamily(QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
	setFont(f);
	auto repaint_info = [this] { info->update(); };
	connect(verticalScrollBar(), &QScrollBar::valueChanged, info, repaint_info);
	connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, info, repaint_info);
	connect(document(), &QTextDocument::contentsChanged, info, repaint_info);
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
	render(entries.size() - 1);
	placeInfo();
	if (at_bottom)
		bar->setValue(bar->maximum());
}

void RxView::clearAll() {
	entries.clear();
	rebuild();
}

void RxView::rebuild() {
	clear();
	info->reset();
	for (int i = 0; i < entries.size(); ++i)
		render(i);
	placeInfo();
	verticalScrollBar()->setValue(verticalScrollBar()->maximum());
}

void RxView::render(int index) {
	const LogEntry &e = entries[index];
	info->fit(e);

	QTextCursor c(document());
	c.movePosition(QTextCursor::End);
	if (index > 0)
		c.insertBlock(QTextBlockFormat());
	// The first block names its message, for the info column; the other lines
	// of a message are blocks of their own without a number.
	c.block().setUserState(index);
	QTextCharFormat body;
	body.setFont(font());
	if (e.text.isEmpty())
		body.setForeground(muted_color(palette()));
	else
		body.setForeground(e.kind == LogEntry::Kind::Sent ? sent_color(palette()) : palette().color(QPalette::Text));
	c.insertText(e.text.isEmpty() ? e.info : e.text, body);
}

void RxView::placeInfo() {
	int w = info->wantedWidth();
	if (viewportMargins().left() != w)
		setViewportMargins(w, 0, 0, 0);
	QRect r = contentsRect();
	info->setGeometry(r.left(), r.top(), w, viewport()->height());
}

void RxView::resizeEvent(QResizeEvent *event) {
	QTextEdit::resizeEvent(event);
	placeInfo();
}

void RxView::contextMenuEvent(QContextMenuEvent *event) {
	showMenu(event->globalPos(), QString());
}

void RxView::showMenu(const QPoint &global_pos, const QString &clicked_call) {
	QMenu *menu = createStandardContextMenu();
	QString selected = textCursor().selectedText();
	// QTextEdit uses U+2029 between paragraphs in selectedText().
	selected.replace(QChar(0x2029), '\n');
	// Offer the selected word (e.g. double-clicked in a message) or the
	// call sign under the mouse as the other station, at the top.
	QString call = call_sign_from_text(selected);
	if (call.isEmpty())
		call = clicked_call;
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
	menu->exec(global_pos);
	delete menu;
}

void RxView::changeEvent(QEvent *event) {
	QTextEdit::changeEvent(event);
	if (event->type() == QEvent::PaletteChange)
		rebuild();
}

}
