#pragma once

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/QQmlParserStatus>
#include <QtQml/qqmlregistration.h>

// The forecast for one place from MET Norway's Locationforecast 2.0 (`complete`), the data
// behind yr.no. It is fetched again once the last answer has expired (about every half hour),
// at a random minute after that, as MET's terms ask; with If-Modified-Since, so an unchanged
// forecast isn't sent again. The last answer is kept on disk (~/.cache/tvshell/weather), so
// the forecast is there at once after a start or a wake.
//
// The series, as lists of numbers indexed alike (NaN where a value is missing):
//   series:  times (ms since the epoch, hourly for about 2.5 days, then every 6 hours),
//            temperature, temperatureLow, temperatureHigh (10th and 90th percentile, °C),
//            humidity (%), wind, windLow, windHigh (m/s), windFrom (degrees, 0 = north),
//            cloudsLow, cloudsMedium, cloudsHigh, fog (% of the sky; fog only in the
//            first 2.5 days)
//   periods: what falls in a stretch of time, the stretches back to back: start (ms),
//            hours (1, then 6), symbol (yr's symbol code, its icon's name), precipitation,
//            precipitationMax (mm in the stretch)
class WeatherForecast : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT

    Q_PROPERTY(QString name READ name WRITE setName NOTIFY placeChanged)
    Q_PROPERTY(double latitude READ latitude WRITE setLatitude NOTIFY placeChanged)
    Q_PROPERTY(double longitude READ longitude WRITE setLongitude NOTIFY placeChanged)

    Q_PROPERTY(bool loaded READ loaded NOTIFY forecastChanged)
    // When MET made the forecast.
    Q_PROPERTY(QDateTime made READ made NOTIFY forecastChanged)
    Q_PROPERTY(QVariantMap series READ series NOTIFY forecastChanged)
    Q_PROPERTY(QVariantMap periods READ periods NOTIFY forecastChanged)

    // The weather now: this hour's symbol and temperature ("" and NaN before a forecast).
    Q_PROPERTY(QString symbol READ symbol NOTIFY nowChanged)
    Q_PROPERTY(double temperature READ temperature NOTIFY nowChanged)

public:
    explicit WeatherForecast(QObject *parent = nullptr);

    QString name() const { return m_name; }
    void setName(const QString &name);
    double latitude() const { return m_latitude; }
    void setLatitude(double latitude);
    double longitude() const { return m_longitude; }
    void setLongitude(double longitude);

    void classBegin() override {}
    // The place is set: the cached forecast, then a fresh one when that has expired.
    void componentComplete() override;

    bool loaded() const { return !m_times.isEmpty(); }
    QDateTime made() const { return m_made; }
    QVariantMap series() const { return m_series; }
    QVariantMap periods() const { return m_periods; }
    QString symbol() const { return m_symbol; }
    double temperature() const { return m_temperature; }

signals:
    void placeChanged();
    void forecastChanged();
    void nowChanged();

private:
    QString cachePath() const;
    void loadCache();
    void tick();
    void fetch();
    void scheduleAfter(const QDateTime &expires);
    void retryLater();
    bool parse(const QByteArray &json);
    void updateNow();

    QString m_name;
    double m_latitude = qQNaN();
    double m_longitude = qQNaN();

    QNetworkAccessManager m_network;
    QTimer m_tick;
    bool m_fetching = false;
    QDateTime m_nextFetch;
    int m_retryMinutes = 0;
    QByteArray m_lastModified;

    QDateTime m_made;
    QList<qint64> m_times;
    QList<double> m_temperatures;
    QList<qint64> m_periodStarts;
    QStringList m_periodSymbols;
    QVariantMap m_series;
    QVariantMap m_periods;
    QString m_symbol;
    double m_temperature = qQNaN();
};
