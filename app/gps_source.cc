/*
Current position for the <GPS> macro
*/

#include "gps_source.hh"

#include <QCoreApplication>
#include <QDateTime>
#include <QRegularExpression>

#ifdef CHATTERGRAM_HAVE_POSITIONING
#include <QGeoPositionInfoSource>
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
#include <QPermissions>
#endif
#endif

#include "nmea.hh"
#include "serial_gps.hh"

namespace chattergram {

bool uses_gps_tag(const QString &text) {
	static const QRegularExpression tag("<GPS>", QRegularExpression::CaseInsensitiveOption);
	return text.contains(tag);
}

GpsSource::GpsSource(QObject *parent) : QObject(parent) {}

GpsSource::~GpsSource() {
	stop();
}

bool GpsSource::systemLocationAvailable() {
#ifdef CHATTERGRAM_HAVE_POSITIONING
	return true;
#else
	return false;
#endif
}

void GpsSource::configure(const GpsSettings &settings) {
	if (settings == config)
		return;
	config = settings;
	if (want) {
		stop();
		start();
	}
}

void GpsSource::setWanted(bool wanted) {
	if (wanted == want)
		return;
	want = wanted;
	if (want)
		start();
	else
		stop();
}

void GpsSource::start() {
	if (!config.port.isEmpty()) {
		serial = std::make_unique<SerialGps>();
		std::string error;
		if (!serial->open(config.port.toStdString(), config.baud, error)) {
			serial_error = QString::fromStdString(error);
			serial.reset();
		}
		return;
	}
	startSystemLocation();
}

void GpsSource::stop() {
	serial.reset();
	serial_error.clear();
#ifdef CHATTERGRAM_HAVE_POSITIONING
	if (location) {
		location->stopUpdates();
		delete location;
		location = nullptr;
	}
#endif
	location_error.clear();
	location_gga.clear();
}

void GpsSource::startSystemLocation() {
#ifdef CHATTERGRAM_HAVE_POSITIONING
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
	// macOS asks the user once; without permission the source gets nothing.
	QLocationPermission permission;
	permission.setAccuracy(QLocationPermission::Precise);
	permission.setAvailability(QLocationPermission::WhenInUse);
	switch (qApp->checkPermission(permission)) {
	case Qt::PermissionStatus::Undetermined:
		location_error = tr("waiting for permission to use your location");
		qApp->requestPermission(permission, this, [this](const QPermission &p) {
			if (!want || location)
				return;
			if (p.status() == Qt::PermissionStatus::Granted)
				startSystemLocation();
			else
				location_error = tr("location access was denied; allow it in the system settings or set a GPS port");
		});
		return;
	case Qt::PermissionStatus::Denied:
		location_error = tr("location access was denied; allow it in the system settings or set a GPS port");
		return;
	case Qt::PermissionStatus::Granted:
		break;
	}
#endif
	location = QGeoPositionInfoSource::createDefaultSource(this);
	if (!location) {
		location_error = tr("this computer has no location service; set a GPS port in Settings");
		return;
	}
	location_error = tr("waiting for a position from the computer");
	location->setPreferredPositioningMethods(QGeoPositionInfoSource::AllPositioningMethods);
	location->setUpdateInterval(5000);
	connect(location, &QGeoPositionInfoSource::positionUpdated, this, [this](const QGeoPositionInfo &info) {
		QGeoCoordinate c = info.coordinate();
		if (!c.isValid())
			return;
		GpsFix f;
		f.latitude = c.latitude();
		f.longitude = c.longitude();
		if (c.type() == QGeoCoordinate::Coordinate3D) {
			f.has_altitude = true;
			f.altitude_m = c.altitude();
		}
		QDateTime t = info.timestamp().isValid() ? info.timestamp() : QDateTime::currentDateTimeUtc();
		f.utc_ms = t.toMSecsSinceEpoch();
		location_gga = QString::fromStdString(format_gga(f));
		location_error.clear();
	});
	connect(location, &QGeoPositionInfoSource::errorOccurred, this, [this](QGeoPositionInfoSource::Error e) {
		if (e == QGeoPositionInfoSource::AccessError)
			location_error = tr("location access was denied; allow it in the system settings or set a GPS port");
		else if (e == QGeoPositionInfoSource::ClosedError)
			location_error = tr("the location service was turned off");
		else if (e != QGeoPositionInfoSource::NoError && e != QGeoPositionInfoSource::UpdateTimeoutError)
			location_error = tr("the location service failed");
	});
	location->startUpdates();
#else
	location_error = tr("set a GPS port in Settings → GPS (this build cannot use the computer's location)");
#endif
}

QString GpsSource::currentGga() const {
	if (!want)
		return {};
	if (serial)
		return QString::fromStdString(serial->current_gga());
	if (!config.port.isEmpty())
		return {};
	// The computer's location counts while its updates keep running
	// without an error; the sentence carries the time of the fix.
	return location_error.isEmpty() ? location_gga : QString();
}

QString GpsSource::status() const {
	if (!currentGga().isEmpty())
		return {};
	if (!want)
		return tr("GPS is off");
	if (!config.port.isEmpty())
		return serial ? QString::fromStdString(serial->status()) : serial_error;
	return location_error.isEmpty() ? tr("no position yet") : location_error;
}

}
