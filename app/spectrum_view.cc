/*
Spectrum line plot above a scrolling waterfall, with the input level
meter at its right
*/

#include "spectrum_view.hh"

#include <QHelpEvent>
#include <QPainter>
#include <QToolTip>

#include <algorithm>

#include "modem.hh"

namespace chattergram {

namespace {

constexpr int kAxisHeight = 18;
constexpr int kMeterWidth = 20;
constexpr int kMeterGap = 4;
// The meter shows -60..0 dBFS.
constexpr float kMeterFloor = -60;
// Good receive levels: peaks between these.
constexpr float kGoodLow = -30, kGoodHigh = -3;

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

void SpectrumView::setLevel(float peak_dbfs, float rms_dbfs, bool clip) {
	if (peak_dbfs == peak && rms_dbfs == rms && clip == clipping)
		return;
	peak = peak_dbfs;
	rms = rms_dbfs;
	clipping = clip;
	QWidget::update(meterRect().adjusted(-1, -kAxisHeight, 1, 1));
}

QRect SpectrumView::meterRect() const {
	return QRect(width() - kMeterWidth, kAxisHeight, kMeterWidth, height() - kAxisHeight);
}

QString SpectrumView::levelText() const {
	if (peak <= -119)
		return tr("Input level: no input (muted while transmitting)");
	QString s = tr("Input level: peak %1 dBFS, average %2 dBFS").arg(peak, 0, 'f', 1).arg(rms, 0, 'f', 1);
	if (clipping)
		s += tr("\nClipping: turn the radio's volume or the input level down.");
	else if (peak < kGoodLow)
		s += tr("\nQuiet: signal peaks around -10 dBFS decode best.");
	return s;
}

bool SpectrumView::event(QEvent *e) {
	if (e->type() == QEvent::ToolTip) {
		auto *help = static_cast<QHelpEvent *>(e);
		if (help->pos().x() >= meterRect().left() - kMeterGap) {
			QToolTip::showText(help->globalPos(), levelText(), this);
			return true;
		}
	}
	return QWidget::event(e);
}

void SpectrumView::paintEvent(QPaintEvent *) {
	QPainter p(this);
	p.fillRect(rect(), palette().color(QPalette::Window));
	// Frequency scale on top, the waterfall below it, as on the phone. The
	// spectrum curve is not drawn: with little signal it was mostly empty
	// space, and the waterfall shows the same signals.
	int spectrogram_width = width() - kMeterWidth - kMeterGap;
	QRect axis_rect(0, 0, spectrogram_width, kAxisHeight);
	QRect spectrogram_rect(0, kAxisHeight, spectrogram_width, height() - kAxisHeight);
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
		int x = static_cast<int>(khz * 1000 / span * spectrogram_width);
		// Ticks point down at the waterfall, labels above them.
		p.drawLine(x, axis_rect.bottom() - 3, x, axis_rect.bottom());
		QString label = tr("%1 kHz").arg(khz);
		int w = p.fontMetrics().horizontalAdvance(label);
		int lx = std::clamp(x - w / 2, 0, spectrogram_width - w);
		p.drawText(QRect(lx, axis_rect.top(), w, kAxisHeight - 4), Qt::AlignCenter, label);
	}

	// Input level: the average as a bar, the peak as a line, red when the
	// input clipped in the last second. The band of good peak levels is
	// marked on the scale.
	QRect m = meterRect();
	p.fillRect(m, Qt::black);
	auto y_of = [&](float db) {
		float f = std::clamp((db - kMeterFloor) / -kMeterFloor, 0.0f, 1.0f);
		return m.bottom() - static_cast<int>(f * (m.height() - 1));
	};
	p.fillRect(QRect(QPoint(m.left(), y_of(kGoodHigh)), QPoint(m.left() + 1, y_of(kGoodLow))), QColor(0x4caf50));
	if (rms > kMeterFloor) {
		QColor bar = clipping ? QColor(0xe53935) : peak > kGoodHigh ? QColor(0xfdd835) : QColor(0x66bb6a);
		p.fillRect(QRect(QPoint(m.left() + 2, y_of(rms)), m.bottomRight()), bar);
	}
	if (peak > kMeterFloor) {
		p.setPen(clipping ? QColor(0xe53935) : QColor(Qt::white));
		p.drawLine(m.left() + 2, y_of(peak), m.right(), y_of(peak));
	}
	if (clipping)
		p.fillRect(QRect(m.left(), m.top(), m.width(), 4), QColor(0xe53935));
}

void SpectrumView::showEvent(QShowEvent *) {
	emit visibilityChanged(true);
}

void SpectrumView::hideEvent(QHideEvent *) {
	emit visibilityChanged(false);
}

}
