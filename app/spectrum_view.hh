/*
Spectrum line plot above a scrolling waterfall, with the input level
meter at its right
*/

#pragma once

#include <QImage>
#include <QWidget>

namespace chattergram {

class SpectrumView : public QWidget {
	Q_OBJECT

public:
	explicit SpectrumView(QWidget *parent = nullptr);

	// Spectrum line colour that contrasts with the current palette.
	unsigned tint() const;

public slots:
	void setImages(const QImage &spectrum, const QImage &spectrogram);

	// In dBFS; -120 = no input (muted while transmitting).
	void setLevel(float peak_dbfs, float rms_dbfs, bool clipping);

signals:
	void visibilityChanged(bool visible);

protected:
	void paintEvent(QPaintEvent *) override;

	void showEvent(QShowEvent *) override;

	void hideEvent(QHideEvent *) override;

	QSize sizeHint() const override;

	bool event(QEvent *e) override;

private:
	QImage spectrum_image;
	QImage spectrogram_image;
	float peak = -120, rms = -120;
	bool clipping = false;

	QRect meterRect() const;

	QString levelText() const;
};

}
