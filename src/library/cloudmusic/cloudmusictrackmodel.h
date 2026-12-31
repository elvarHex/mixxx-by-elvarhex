#pragma once

#include <QHash>
#include <QVector>

#include "library/basetracktablemodel.h"
#include "library/cloudmusic/cloudmusictrack.h"

class CloudMusicProvider;
class TrackCollectionManager;

class CloudMusicTrackModel final : public BaseTrackTableModel {
    Q_OBJECT
  public:
    CloudMusicTrackModel(QObject* parent,
            TrackCollectionManager* trackCollectionManager,
            CloudMusicProvider* provider);

    void setTracks(QVector<CloudMusicTrack> tracks);
    void setPlaylistId(const QString& playlistId);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    TrackPointer getTrack(const QModelIndex& index) const override;
    TrackId getTrackId(const QModelIndex& index) const override;
    QString getTrackLocation(const QModelIndex& index) const override;
    QUrl getTrackUrl(const QModelIndex& index) const override;
    CoverInfo getCoverInfo(const QModelIndex& index) const override;
    const QVector<int> getTrackRows(TrackId trackId) const override;
    void search(const QString& searchText) override;
    const QString currentSearch() const override;
    bool isColumnInternal(int column) override;
    bool isColumnHiddenByDefault(int column) override;
    TrackModel::SortColumnId sortColumnIdFromColumnIndex(int column) const override;
    int columnIndexFromSortColumnId(TrackModel::SortColumnId sortColumn) const override;
    QString modelKey(bool noSearch) const override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

  protected:
    QVariant rawValue(const QModelIndex& index) const override;

  private:
    const CloudMusicTrack* trackAt(const QModelIndex& index) const;

    CloudMusicProvider* const m_provider;
    QVector<CloudMusicTrack> m_tracks;
    mutable QHash<TrackId, int> m_rowsByTrackId;
    QString m_currentSearch;
};
