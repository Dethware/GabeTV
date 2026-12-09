#include "NavidromeConfig.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>

bool NavidromeConfig::isComplete() const
{
    return url.isValid() && !user.isEmpty() && !password.isEmpty();
}

QString NavidromeConfig::path()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
        .filePath(QStringLiteral("music/navidrome.conf"));
}

NavidromeConfig NavidromeConfig::load()
{
    QSettings file(path(), QSettings::IniFormat);
    file.beginGroup(QStringLiteral("navidrome"));
    return {
        .url = QUrl(file.value(QStringLiteral("url")).toString()),
        .user = file.value(QStringLiteral("user")).toString(),
        .password = file.value(QStringLiteral("password")).toString(),
    };
}
