/*
Spectrum line plot above a scrolling waterfall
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

signals:
	void visibilityChanged(bool visible);

protected:
	void paintEvent(QPaintEvent *) override;

	void showEvent(QShowEvent *) override;

	void hideEvent(QHideEvent *) override;

	QSize sizeHint() const override;

private:
	QImage spectrum_image;
	QImage spectrogram_image;
};

}
