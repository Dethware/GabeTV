#pragma once

#include <QString>
#include <QUrl>

// Where Navidrome is and as whom the TV signs in: ~/.config/music/navidrome.conf, made by hand
// on the Steam Machine (README.md, Setup). The password stays there: it never goes into the
// repository, the log or a message.
struct NavidromeConfig
{
    QUrl url;
    QString user;
    QString password;

    bool isComplete() const;

    // The file's path, and what it holds (empty fields when it isn't there).
    static QString path();
    static NavidromeConfig load();
};
