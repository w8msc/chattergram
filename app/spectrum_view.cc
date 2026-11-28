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
	setMinimumHeight(kSpectrumHeight / 2 + kSpectrogramHeight / 2 + kAxisHeight);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	setToolTip(tr("Spectrum (top) and waterfall (bottom) of the received audio"));
}

QSize SpectrumView::sizeHint() const {
	return {2 * kSpectrumWidth, (kSpectrumHeight + kSpectrogramHeight) * 3 / 4 + kAxisHeight};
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
	int h = height() - kAxisHeight;
	int top = h * kSpectrumHeight / (kSpectrumHeight + kSpectrogramHeight);
	QRect spectrum_rect(0, 0, width(), top);
	QRect axis_rect(0, top, width(), kAxisHeight);
	QRect spectrogram_rect(0, top + kAxisHeight, width(), h - top);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	if (!spectrum_image.isNull())
		p.drawImage(spectrum_rect, spectrum_image);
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
		p.drawLine(x, axis_rect.top(), x, axis_rect.top() + 4);
		QString label = tr("%1 kHz").arg(khz);
		int w = p.fontMetrics().horizontalAdvance(label);
		int lx = std::clamp(x - w / 2, 0, width() - w);
		p.drawText(QRect(lx, axis_rect.top() + 3, w, kAxisHeight - 3), Qt::AlignCenter, label);
	}
}

void SpectrumView::showEvent(QShowEvent *) {
	emit visibilityChanged(true);
}

void SpectrumView::hideEvent(QHideEvent *) {
	emit visibilityChanged(false);
}

}
