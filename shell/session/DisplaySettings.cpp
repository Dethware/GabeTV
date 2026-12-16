#include "DisplaySettings.h"

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QSettings>
#include <QStandardPaths>
#include <QtMath>

Q_LOGGING_CATEGORY(lcDisplay, "tvshell.display")

namespace {

constexpr double MinScale = 0.5;
constexpr double MaxScale = 3.0;

QString configPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/tvshell/tvshell.conf");
}

} // namespace

DisplaySettings::DisplaySettings(QObject *parent)
    : QObject(parent)
{
    QSettings settings(configPath(), QSettings::IniFormat);
    bool ok = false;
    const double saved = settings.value(QStringLiteral("display/scale")).toDouble(&ok);
    if (ok && saved > 0)
        m_scale = qBound(MinScale, saved, MaxScale);
    m_initialScale = m_scale;
}

void DisplaySettings::setScale(double scale)
{
    const double clamped = qBound(MinScale, scale, MaxScale);
    if (qAbs(m_scale - clamped) < 0.005)
        return;
    m_scale = clamped;
    QSettings settings(configPath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("display/scale"), m_scale);
    qCInfo(lcDisplay) << "interface scale set to" << qRound(m_scale * 100) << "%";
    emit scaleChanged();
}

bool DisplaySettings::restartNeeded() const
{
    return qAbs(m_scale - m_initialScale) >= 0.005;
}

void DisplaySettings::applyIfNeeded() const
{
    if (!restartNeeded())
        return;
    qCInfo(lcDisplay) << "restarting to apply interface scale" << qRound(m_scale * 100) << "%";
    QCoreApplication::exit(RestartExitCode);
}
