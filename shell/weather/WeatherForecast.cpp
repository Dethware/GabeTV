#include "WeatherForecast.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QLoggingCategory>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimeZone>
#include <QUrlQuery>

Q_LOGGING_CATEGORY(lcWeather, "tvshell.weather")

namespace {

const QString Endpoint = QStringLiteral("https://api.met.no/weatherapi/locationforecast/2.0/complete");
// MET's terms: name the program and a way to reach whoever runs it.
const QByteArray UserAgent = "GabeTV github.com/Dethware/GabeTV";

constexpr int TickMs = 60 * 1000;
constexpr int TransferTimeoutMs = 30 * 1000;
// After the answer expires: a random wait in this range, so requests don't bunch up.
constexpr int SpreadMinSeconds = 60;
constexpr int SpreadMaxSeconds = 10 * 60;
// Never sooner than this after a fetch, whatever Expires says.
constexpr int MinIntervalSeconds = 10 * 60;
// After a failure: 1, 2, 5, 10, then every 15 minutes. After 429 (too many requests): an hour.
constexpr int RetryMinutes[] = {1, 2, 5, 10, 15};
constexpr int ThrottledMinutes = 60;

// "Wed, 02 Dec 2026 16:47:27 GMT"
QDateTime httpDate(const QByteArray &value)
{
    QDateTime date = QLocale::c().toDateTime(QString::fromLatin1(value), QStringLiteral("ddd, dd MMM yyyy hh:mm:ss 'GMT'"));
    date.setTimeZone(QTimeZone::UTC);
    return date;
}

double number(const QJsonObject &details, const char *key)
{
    const QJsonValue value = details.value(QLatin1StringView(key));
    return value.isDouble() ? value.toDouble() : qQNaN();
}

} // namespace

WeatherForecast::WeatherForecast(QObject *parent)
    : QObject(parent)
{
    m_tick.setInterval(TickMs);
    connect(&m_tick, &QTimer::timeout, this, &WeatherForecast::tick);
}

void WeatherForecast::setName(const QString &name)
{
    if (m_name == name)
        return;
    m_name = name;
    emit placeChanged();
}

void WeatherForecast::setLatitude(double latitude)
{
    if (m_latitude == latitude)
        return;
    m_latitude = latitude;
    emit placeChanged();
}

void WeatherForecast::setLongitude(double longitude)
{
    if (m_longitude == longitude)
        return;
    m_longitude = longitude;
    emit placeChanged();
}

void WeatherForecast::componentComplete()
{
    if (qIsNaN(m_latitude) || qIsNaN(m_longitude)) {
        qCWarning(lcWeather) << m_name << "has no coordinates";
        return;
    }
    loadCache();
    // The clock that also moves "now" along the forecast. It runs on the wall clock, so a
    // fetch that fell due during a sleep happens within a minute of the wake.
    m_tick.start();
    tick();
}

// One file per place, named by its coordinates: the answer as it came, and its two headers.
QString WeatherForecast::cachePath() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
           + QStringLiteral("/tvshell/weather/%1_%2").arg(m_latitude, 0, 'f', 4).arg(m_longitude, 0, 'f', 4);
}

void WeatherForecast::loadCache()
{
    QFile body(cachePath() + QStringLiteral(".json"));
    QFile headers(cachePath() + QStringLiteral(".headers"));
    if (!body.open(QIODevice::ReadOnly) || !headers.open(QIODevice::ReadOnly) || !parse(body.readAll()))
        return;
    const QList<QByteArray> lines = headers.readAll().split('\n');
    m_lastModified = lines.value(0);
    m_nextFetch = httpDate(lines.value(1));
    qCInfo(lcWeather) << m_name << "forecast made" << m_made.toLocalTime().toString(QStringLiteral("d MMM hh:mm"))
                      << "from the cache";
}

void WeatherForecast::tick()
{
    updateNow();
    if (!m_fetching && (!m_nextFetch.isValid() || QDateTime::currentDateTimeUtc() >= m_nextFetch))
        fetch();
}

void WeatherForecast::fetch()
{
    QUrl url(Endpoint);
    // At most 4 decimals (MET's terms): about 10 m.
    url.setQuery(QUrlQuery{{QStringLiteral("lat"), QString::number(m_latitude, 'f', 4)},
                           {QStringLiteral("lon"), QString::number(m_longitude, 'f', 4)}});
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, UserAgent);
    if (!m_lastModified.isEmpty() && loaded())
        request.setRawHeader("If-Modified-Since", m_lastModified);
    request.setTransferTimeout(TransferTimeoutMs);

    m_fetching = true;
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_fetching = false;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray expiresHeader = reply->rawHeader("Expires");
        const QDateTime expires = httpDate(expiresHeader);

        if (status == 304) {
            m_retryMinutes = 0;
            const QByteArray lastModified = reply->rawHeader("Last-Modified");
            if (!lastModified.isEmpty())
                m_lastModified = lastModified;
            if (!expiresHeader.isEmpty()) {
                QDir().mkpath(QFileInfo(cachePath()).path());
                QSaveFile headerFile(cachePath() + QStringLiteral(".headers"));
                if (headerFile.open(QIODevice::WriteOnly)) {
                    headerFile.write(m_lastModified + '\n' + expiresHeader + '\n');
                    headerFile.commit();
                }
            }
            scheduleAfter(expires);
            return;
        }
        if (status == 429) {
            qCWarning(lcWeather) << m_name << "MET asks for fewer requests (429): waiting" << ThrottledMinutes << "minutes";
            m_nextFetch = QDateTime::currentDateTimeUtc().addSecs(ThrottledMinutes * 60);
            return;
        }
        if ((status != 200 && status != 203) || reply->error() != QNetworkReply::NoError) {
            qCWarning(lcWeather) << m_name << "fetch failed:" << status << reply->errorString();
            retryLater();
            return;
        }
        // 203: the product is deprecated or in beta; it keeps working for about a month.
        if (status == 203)
            qCWarning(lcWeather) << "MET marks Locationforecast 2.0 as deprecated (203): a new version is due";

        const QByteArray body = reply->readAll();
        if (!parse(body)) {
            qCWarning(lcWeather) << m_name << "the forecast couldn't be read";
            retryLater();
            return;
        }
        m_retryMinutes = 0;
        m_lastModified = reply->rawHeader("Last-Modified");
        QDir().mkpath(QFileInfo(cachePath()).path());
        QSaveFile bodyFile(cachePath() + QStringLiteral(".json"));
        QSaveFile headerFile(cachePath() + QStringLiteral(".headers"));
        if (bodyFile.open(QIODevice::WriteOnly) && headerFile.open(QIODevice::WriteOnly)) {
            bodyFile.write(body);
            headerFile.write(m_lastModified + '\n' + expiresHeader + '\n');
            bodyFile.commit();
            headerFile.commit();
        }
        qCInfo(lcWeather) << m_name << "forecast made" << m_made.toLocalTime().toString(QStringLiteral("d MMM hh:mm"));
        scheduleAfter(expires);
    });
}

void WeatherForecast::scheduleAfter(const QDateTime &expires)
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QDateTime earliest = now.addSecs(MinIntervalSeconds);
    m_nextFetch = (expires.isValid() && expires > earliest ? expires : earliest)
                      .addSecs(QRandomGenerator::global()->bounded(SpreadMinSeconds, SpreadMaxSeconds));
}

void WeatherForecast::retryLater()
{
    const int steps = int(std::size(RetryMinutes));
    const int minutes = RetryMinutes[qMin(m_retryMinutes, steps - 1)];
    m_retryMinutes = qMin(m_retryMinutes + 1, steps - 1);
    m_nextFetch = QDateTime::currentDateTimeUtc().addSecs(minutes * 60);
}

bool WeatherForecast::parse(const QByteArray &json)
{
    const QJsonObject properties = QJsonDocument::fromJson(json).object().value(QLatin1StringView("properties")).toObject();
    const QJsonArray timeseries = properties.value(QLatin1StringView("timeseries")).toArray();
    if (timeseries.isEmpty())
        return false;

    QList<qint64> times;
    QList<double> temperatures;
    QVariantList timesOut, temperature, temperatureLow, temperatureHigh, humidity, wind, windLow, windHigh, windFrom,
        cloudsLow, cloudsMedium, cloudsHigh, fog;
    QList<qint64> periodStarts;
    QStringList periodSymbols;
    QVariantList startsOut, hoursOut, precipitation, precipitationMax;
    qint64 coveredUntil = 0;

    for (const QJsonValue &entryValue : timeseries) {
        const QJsonObject entry = entryValue.toObject();
        const qint64 time = QDateTime::fromString(entry.value(QLatin1StringView("time")).toString(), Qt::ISODate)
                                .toMSecsSinceEpoch();
        const QJsonObject data = entry.value(QLatin1StringView("data")).toObject();
        const QJsonObject details = data.value(QLatin1StringView("instant")).toObject()
                                        .value(QLatin1StringView("details")).toObject();
        times.append(time);
        temperatures.append(number(details, "air_temperature"));
        timesOut.append(double(time));
        temperature.append(temperatures.last());
        temperatureLow.append(number(details, "air_temperature_percentile_10"));
        temperatureHigh.append(number(details, "air_temperature_percentile_90"));
        humidity.append(number(details, "relative_humidity"));
        wind.append(number(details, "wind_speed"));
        windLow.append(number(details, "wind_speed_percentile_10"));
        windHigh.append(number(details, "wind_speed_percentile_90"));
        windFrom.append(number(details, "wind_from_direction"));
        cloudsLow.append(number(details, "cloud_area_fraction_low"));
        cloudsMedium.append(number(details, "cloud_area_fraction_medium"));
        cloudsHigh.append(number(details, "cloud_area_fraction_high"));
        fog.append(number(details, "fog_area_fraction"));

        // Hourly while there are hours, then the 6-hour stretches; each stretch starts where
        // the last one ended.
        if (time < coveredUntil)
            continue;
        int hours = 1;
        QJsonObject period = data.value(QLatin1StringView("next_1_hours")).toObject();
        if (period.isEmpty()) {
            hours = 6;
            period = data.value(QLatin1StringView("next_6_hours")).toObject();
        }
        if (period.isEmpty())
            continue;
        const QJsonObject periodDetails = period.value(QLatin1StringView("details")).toObject();
        periodStarts.append(time);
        periodSymbols.append(period.value(QLatin1StringView("summary")).toObject()
                                 .value(QLatin1StringView("symbol_code")).toString());
        startsOut.append(double(time));
        hoursOut.append(hours);
        precipitation.append(number(periodDetails, "precipitation_amount"));
        precipitationMax.append(number(periodDetails, "precipitation_amount_max"));
        coveredUntil = time + qint64(hours) * 3600 * 1000;
    }

    m_made = QDateTime::fromString(properties.value(QLatin1StringView("meta")).toObject()
                                       .value(QLatin1StringView("updated_at")).toString(), Qt::ISODate);
    m_times = times;
    m_temperatures = temperatures;
    m_periodStarts = periodStarts;
    m_periodSymbols = periodSymbols;
    m_series = {{QStringLiteral("times"), timesOut},
                {QStringLiteral("temperature"), temperature},
                {QStringLiteral("temperatureLow"), temperatureLow},
                {QStringLiteral("temperatureHigh"), temperatureHigh},
                {QStringLiteral("humidity"), humidity},
                {QStringLiteral("wind"), wind},
                {QStringLiteral("windLow"), windLow},
                {QStringLiteral("windHigh"), windHigh},
                {QStringLiteral("windFrom"), windFrom},
                {QStringLiteral("cloudsLow"), cloudsLow},
                {QStringLiteral("cloudsMedium"), cloudsMedium},
                {QStringLiteral("cloudsHigh"), cloudsHigh},
                {QStringLiteral("fog"), fog}};
    m_periods = {{QStringLiteral("start"), startsOut},
                 {QStringLiteral("hours"), hoursOut},
                 {QStringLiteral("symbol"), periodSymbols},
                 {QStringLiteral("precipitation"), precipitation},
                 {QStringLiteral("precipitationMax"), precipitationMax}};
    emit forecastChanged();
    updateNow();
    return true;
}

// The time step this hour falls in, and the stretch that covers it.
void WeatherForecast::updateNow()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QString symbol;
    double temperature = qQNaN();
    if (!m_times.isEmpty()) {
        qsizetype i = 0;
        while (i + 1 < m_times.size() && m_times[i + 1] <= now)
            ++i;
        temperature = m_temperatures[i];
        for (qsizetype j = 0; j < m_periodStarts.size(); ++j) {
            if (m_periodStarts[j] > now)
                break;
            symbol = m_periodSymbols[j];
        }
        if (symbol.isEmpty() && !m_periodSymbols.isEmpty())
            symbol = m_periodSymbols.first();
    }
    if (symbol == m_symbol && (temperature == m_temperature || (qIsNaN(temperature) && qIsNaN(m_temperature))))
        return;
    m_symbol = symbol;
    m_temperature = temperature;
    emit nowChanged();
}
