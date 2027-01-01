#pragma once

#include <QString>

struct CloudMusicTrack {
    QString id;
    QString title;
    QString artist;
    double durationSeconds{0.0};
    QString thumbnailUrl;
    QString streamUrl;

    QString providerId() const {
        return QStringLiteral("yt-") + id;
    }
};
