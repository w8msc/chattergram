/*
Current position for the <GPS> macro

A GPS receiver on a serial/USB port when one is set in Settings
(gps/serial_gps, its own GGA sentences), otherwise the computer's location
through Qt Positioning when the app was built with it (macOS Location
Services, GeoClue on Linux; the GGA sentence is made by core/nmea).
Runs only while wanted, i.e. while some macro uses <GPS>, so nobody is
asked for location access otherwise.
*/

#pragma once

#include <QObject>
#include <QString>

#include <memory>

#include "settings.hh"

class QGeoPositionInfoSource;

namespace chattergram {

class SerialGps;

class GpsSource : public QObject {
	Q_OBJECT

public:
	explicit GpsSource(QObject *parent = nullptr);

	~GpsSource() override;

	// Where to read from; restarts a running source if it changed.
	void configure(const GpsSettings &settings);

	// Start (true) or stop (false) reading.
	void setWanted(bool wanted);

	bool wanted() const {
		return want;
	}

	// The current position as a GGA sentence, or empty (see status()).
	QString currentGga() const;

	// Why currentGga() is empty, for the status bar, e.g. "the GPS has no
	// position fix yet". Empty while there is a position.
	QString status() const;

	// True if the computer's location can be used (built with Qt
	// Positioning).
	static bool systemLocationAvailable();

private:
	void start();

	void stop();

	void startSystemLocation();

	GpsSettings config;
	bool want = false;
	std::unique_ptr<SerialGps> serial;
	QString serial_error;
	QGeoPositionInfoSource *location = nullptr;
	QString location_error;
	QString location_gga;  // the last position from the computer
};

// True if the macro text uses <GPS> (in any case).
bool uses_gps_tag(const QString &text);

}
