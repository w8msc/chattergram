/*
Spectrum line plot above a scrolling waterfall
*/

#include "spectrum_view.hh"

#include <QPainter>

#include <algorithm>

#include "modem.hh"

namespace chattergram {

namespace {

constexpr int kAxisHeight = 18;

}

SpectrumView::SpectrumView(QWidget *parent) : QWidget(parent) {
	setAttribute(Qt::WA_OpaquePaintEvent);
	setMinimumHeight(kSpectrogramHeight / 2 + kAxisHeight);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	setToolTip(tr("Waterfall of the received audio, 0-4 kHz"));
}

QSize SpectrumView::sizeHint() const {
	return {2 * kSpectrumWidth, kSpectrogramHeight * 3 / 4 + kAxisHeight};
}

unsigned SpectrumView::tint() const {
	return palette().color(QPalette::WindowText).rgba();
}

void SpectrumView::setImages(const QImage &spectrum, const QImage &spectrogram) {
	spectrum_image = spectrum;
	spectrogram_image = spectrogram;
	QWidget::update();
}

void SpectrumView::paintEvent(QPaintEvent *) {
	QPainter p(this);
	p.fillRect(rect(), palette().color(QPalette::Window));
	// Frequency scale on top, the waterfall below it, as on the phone. The
	// spectrum curve is not drawn: with little signal it was mostly empty
	// space, and the waterfall shows the same signals.
	QRect axis_rect(0, 0, width(), kAxisHeight);
	QRect spectrogram_rect(0, kAxisHeight, width(), height() - kAxisHeight);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	p.fillRect(spectrogram_rect, Qt::black);
	if (!spectrogram_image.isNull())
		p.drawImage(spectrogram_rect, spectrogram_image);

	// Frequency axis. The display covers bins 0..359 of an STFT of
	// half an extended symbol, i.e. 360 * rate / (720 * rate / 8000) Hz = 4 kHz
	// regardless of rate.
	const double span = kSpectrumWidth * 8000.0 / 720;
	p.setPen(palette().color(QPalette::WindowText));
	QFont f = font();
	f.setPointSizeF(f.pointSizeF() * 0.8);
	p.setFont(f);
	for (int khz = 0; khz * 1000 <= span; ++khz) {
		int x = static_cast<int>(khz * 1000 / span * width());
		// Ticks point down at the waterfall, labels above them.
		p.drawLine(x, axis_rect.bottom() - 3, x, axis_rect.bottom());
		QString label = tr("%1 kHz").arg(khz);
		int w = p.fontMetrics().horizontalAdvance(label);
		int lx = std::clamp(x - w / 2, 0, width() - w);
		p.drawText(QRect(lx, axis_rect.top(), w, kAxisHeight - 4), Qt::AlignCenter, label);
	}
}

void SpectrumView::showEvent(QShowEvent *) {
	emit visibilityChanged(true);
}

void SpectrumView::hideEvent(QHideEvent *) {
	emit visibilityChanged(false);
}

}
