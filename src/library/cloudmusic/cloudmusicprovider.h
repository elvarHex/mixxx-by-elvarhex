#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPair>
#include <QProcess>
#include <QStringList>
#include <QVector>

#include "library/cloudmusic/cloudmusictrack.h"

class CloudMusicProvider final : public QObject {
    Q_OBJECT
  public:
    explicit CloudMusicProvider(QString settingsPath, QObject* parent = nullptr);

    void initialize();
    void search(const QString& text);
    void loadPlaylists();
    void loadPlaylist(const QString& playlistId);
    QString prepareTrackForDeck(const QString& trackId, const QString& sourceUrl);
    bool prepareTrackForDeck(const QString& trackId,
            const QString& sourceUrl,
            QString* outputPath);

    QString cachePathForTrack(const QString& trackId) const;

  signals:
    void tracksReady(const QVector<CloudMusicTrack>& tracks);
    void playlistsReady(const QVector<QPair<QString, QString>>& playlists);
    void errorOccurred(const QString& message);

  private:
    enum class CommandKind {
        Search,
        Playlists,
        PlaylistTracks,
    };

    bool loadConfiguration();
    void startCommand(CommandKind kind, const QHash<QString, QString>& values);
    void handleCommandFinished(QProcess* process,
            CommandKind kind,
            int exitCode,
            QProcess::ExitStatus exitStatus);
    bool parseTracks(const QByteArray& output, QVector<CloudMusicTrack>* tracks);
    bool parsePlaylists(const QByteArray& output,
            QVector<QPair<QString, QString>>* playlists);
    QStringList commandArguments(const QJsonObject& command,
            const QHash<QString, QString>& values) const;
    QString substituted(QString value, const QHash<QString, QString>& values) const;

    QString m_settingsPath;
    QString m_cacheDirectory;
    QJsonObject m_configuration;
    QHash<int, QProcess*> m_activeProcesses;
};
