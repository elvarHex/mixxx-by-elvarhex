#include "library/cloudmusic/cloudmusictrackmodel.h"

#include <QUrl>
#include <algorithm>

#include "library/cloudmusic/cloudmusicprovider.h"
#include "library/trackcollectionmanager.h"
#include "track/track.h"
#include "track/trackref.h"

#include "moc_cloudmusictrackmodel.cpp"

CloudMusicTrackModel::CloudMusicTrackModel(QObject* parent,
        TrackCollectionManager* trackCollectionManager,
        CloudMusicProvider* provider)
        : BaseTrackTableModel(parent, trackCollectionManager, "mixxx.db.model.cloudmusic"),
          m_provider(provider) {
    initTableColumnsAndHeaderProperties(
            {QStringLiteral("id"),
                    QStringLiteral("artist"),
                    QStringLiteral("title"),
                    QStringLiteral("duration"),
                    QStringLiteral("location")});
}

void CloudMusicTrackModel::setTracks(QVector<CloudMusicTrack> tracks) {
    beginResetModel();
    m_tracks = std::move(tracks);
    m_rowsByTrackId.clear();
    endResetModel();
}

void CloudMusicTrackModel::setPlaylistId(const QString& playlistId) {
    m_currentSearch = playlistId;
    m_provider->loadPlaylist(playlistId);
}

int CloudMusicTrackModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_tracks.size());
}

const CloudMusicTrack* CloudMusicTrackModel::trackAt(const QModelIndex& index) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_tracks.size()) {
        return nullptr;
    }
    return &m_tracks.at(index.row());
}

TrackPointer CloudMusicTrackModel::getTrack(const QModelIndex& index) const {
    const CloudMusicTrack* remoteTrack = trackAt(index);
    if (!remoteTrack) {
        return {};
    }
    const QString filePath = m_provider->prepareTrackForDeck(
            remoteTrack->id, remoteTrack->streamUrl);
    if (filePath.isEmpty()) {
        return {};
    }

    bool alreadyInLibrary = false;
    TrackPointer track = m_pTrackCollectionManager->getOrAddTrack(
            TrackRef::fromFilePath(filePath), &alreadyInLibrary);
    if (!track) {
        return {};
    }
    if (!alreadyInLibrary) {
        track->setArtist(remoteTrack->artist);
        track->setTitle(remoteTrack->title);
        track->setDuration(remoteTrack->durationSeconds);
        m_pTrackCollectionManager->saveTrack(track);
    }
    m_rowsByTrackId.insert(track->getId(), index.row());
    return track;
}

TrackId CloudMusicTrackModel::getTrackId(const QModelIndex& index) const {
    const CloudMusicTrack* remoteTrack = trackAt(index);
    if (!remoteTrack) {
        return {};
    }
    const QString filePath = m_provider->cachePathForTrack(remoteTrack->id);
    const TrackPointer track = m_pTrackCollectionManager->getTrackByRef(
            TrackRef::fromFilePath(filePath));
    if (!track) {
        return {};
    }
    m_rowsByTrackId.insert(track->getId(), index.row());
    return track->getId();
}

QString CloudMusicTrackModel::getTrackLocation(const QModelIndex& index) const {
    const CloudMusicTrack* track = trackAt(index);
    return track ? m_provider->cachePathForTrack(track->id) : QString();
}

QUrl CloudMusicTrackModel::getTrackUrl(const QModelIndex& index) const {
    const QString path = getTrackLocation(index);
    return path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
}

CoverInfo CloudMusicTrackModel::getCoverInfo(const QModelIndex&) const {
    return {};
}

const QVector<int> CloudMusicTrackModel::getTrackRows(TrackId trackId) const {
    const auto it = m_rowsByTrackId.constFind(trackId);
    return it == m_rowsByTrackId.cend() ? QVector<int>() : QVector<int>{it.value()};
}

void CloudMusicTrackModel::search(const QString& searchText) {
    m_currentSearch = searchText;
    m_provider->search(searchText);
}

const QString CloudMusicTrackModel::currentSearch() const {
    return m_currentSearch;
}

bool CloudMusicTrackModel::isColumnInternal(int column) {
    return column == fieldIndex(QStringLiteral("id"));
}

bool CloudMusicTrackModel::isColumnHiddenByDefault(int column) {
    return isColumnInternal(column);
}

TrackModel::SortColumnId CloudMusicTrackModel::sortColumnIdFromColumnIndex(
        int column) const {
    switch (column) {
    case 1:
        return SortColumnId::Artist;
    case 2:
        return SortColumnId::Title;
    case 3:
        return SortColumnId::Duration;
    default:
        return SortColumnId::Invalid;
    }
}

int CloudMusicTrackModel::columnIndexFromSortColumnId(
        TrackModel::SortColumnId sortColumn) const {
    switch (sortColumn) {
    case SortColumnId::Artist:
        return fieldIndex(QStringLiteral("artist"));
    case SortColumnId::Title:
        return fieldIndex(QStringLiteral("title"));
    case SortColumnId::Duration:
        return fieldIndex(QStringLiteral("duration"));
    default:
        return -1;
    }
}

QString CloudMusicTrackModel::modelKey(bool noSearch) const {
    return noSearch ? QStringLiteral("cloudmusic")
                    : QStringLiteral("cloudmusic:") + m_currentSearch;
}

void CloudMusicTrackModel::sort(int column, Qt::SortOrder order) {
    if (column < 0 || column >= columnCount()) {
        return;
    }
    beginResetModel();
    std::stable_sort(m_tracks.begin(),
            m_tracks.end(),
            [column, order](
                    const CloudMusicTrack& left, const CloudMusicTrack& right) {
                if (column == 1) {
                    const int comparison = QString::compare(
                            left.artist, right.artist, Qt::CaseInsensitive);
                    return order == Qt::AscendingOrder ? comparison < 0
                                                       : comparison > 0;
                }
                if (column == 2) {
                    const int comparison = QString::compare(
                            left.title, right.title, Qt::CaseInsensitive);
                    return order == Qt::AscendingOrder ? comparison < 0
                                                       : comparison > 0;
                }
                if (column == 3) {
                    return order == Qt::AscendingOrder
                            ? left.durationSeconds < right.durationSeconds
                            : left.durationSeconds > right.durationSeconds;
                }
                const int comparison =
                        QString::compare(left.providerId(), right.providerId());
                return order == Qt::AscendingOrder ? comparison < 0
                                                   : comparison > 0;
            });
    m_rowsByTrackId.clear();
    endResetModel();
}

QVariant CloudMusicTrackModel::rawValue(const QModelIndex& index) const {
    const CloudMusicTrack* track = trackAt(index);
    if (!track) {
        return {};
    }
    const QString column = columnNameForFieldIndex(index.column());
    if (column == QStringLiteral("id")) {
        return index.row() + 1;
    }
    if (column == QStringLiteral("artist")) {
        return track->artist;
    }
    if (column == QStringLiteral("title")) {
        return track->title;
    }
    if (column == QStringLiteral("duration")) {
        return track->durationSeconds;
    }
    if (column == QStringLiteral("location")) {
        return track->providerId();
    }
    return {};
}
