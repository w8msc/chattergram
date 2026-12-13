/*
Editor for one macro button
*/

#include "macro_dialog.hh"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "appearance.hh"
#include "modem.hh"

namespace chattergram {

MacroDialog::MacroDialog(int index, const Macro &m, const MacroContext &context, QWidget *parent)
	: QDialog(parent), ctx(context) {
	setWindowTitle(tr("Edit Macro F%1").arg(index + 1));
	auto *layout = new QVBoxLayout(this);
	auto *form = new QFormLayout;
	label = new QLineEdit(m.label, this);
	label->setMaxLength(16);
	label->setPlaceholderText(tr("F%1").arg(index + 1));
	form->addRow(tr("Button label:"), label);
	text = new QPlainTextEdit(m.text, this);
	text->setFont(fixed_width_font(text->font()));
	text->setTabChangesFocus(true);
	text->setMinimumSize(420, 90);
	form->addRow(tr("Text:"), text);
	layout->addLayout(form);

	// One button per tag inserts it at the cursor.
	auto *tags = new QGridLayout;
	int i = 0;
	for (const MacroTag &t : macro_tags()) {
		auto *b = new QPushButton(QString::fromLatin1(t.tag), this);
		b->setToolTip(QCoreApplication::translate("Macro", t.description));
		b->setAutoDefault(false);
		b->setFocusPolicy(Qt::NoFocus);
		QString tag = QString::fromLatin1(t.tag);
		connect(b, &QPushButton::clicked, this, [this, tag] {
			text->insertPlainText(tag);
			text->setFocus();
		});
		tags->addWidget(b, i / 6, i % 6);
		++i;
	}
	layout->addLayout(tags);

	// On a line of its own, so the first line of the text isn't shifted.
	layout->addWidget(new QLabel(tr("Preview:"), this));
	preview = new QLabel(this);
	preview->setObjectName("macroPreview");
	preview->setFont(fixed_width_font(preview->font()));
	preview->setWordWrap(true);
	preview->setTextFormat(Qt::PlainText);
	preview->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(preview);
	notes = new QLabel(this);
	notes->setWordWrap(true);
	notes->setTextFormat(Qt::PlainText);
	layout->addWidget(notes);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Reset, this);
	buttons->button(QDialogButtonBox::Reset)->setText(tr("Clear"));
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(buttons->button(QDialogButtonBox::Reset), &QPushButton::clicked, this, [this] {
		label->clear();
		text->clear();
	});
	layout->addWidget(buttons);

	connect(text, &QPlainTextEdit::textChanged, this, &MacroDialog::updatePreview);
	updatePreview();
}

Macro MacroDialog::macro() const {
	return {label->text().trimmed(), text->toPlainText()};
}

void MacroDialog::updatePreview() {
	MacroResult r = expand_macro(text->toPlainText(), ctx);
	QStringList actions;
	if (r.clear)
		actions << tr("clears the transmit pane");
	if (r.ping)
		actions << tr("sends a ping");
	if (r.transmit)
		actions << tr("transmits");
	preview->setText(r.text.isEmpty() ? tr("(no text)") : r.text);
	QStringList lines;
	int bytes = r.text.toUtf8().size();
	if (bytes > kPayloadMax)
		lines << tr("%1 bytes, sent as several messages").arg(bytes);
	if (!actions.isEmpty())
		lines << tr("Then %1.").arg(actions.join(tr(", then ")));
	if (!r.missing.isEmpty())
		lines << tr("Currently empty: %1").arg(r.missing.join(", "));
	notes->setText(lines.join('\n'));
	notes->setVisible(!lines.isEmpty());
}

}
