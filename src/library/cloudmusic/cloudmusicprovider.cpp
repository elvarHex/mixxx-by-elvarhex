#include "library/cloudmusic/cloudmusicprovider.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSaveFile>
#include <utility>

#include "moc_cloudmusicprovider.cpp"

namespace {

const QString kConfigResource =
        QStringLiteral(":/library/cloudmusic/provider_config.json");

QJsonArray resultArray(const QJsonDocument& document, const QString& key) {
    if (document.isArray()) {
        return document.array();
    }
    const QJsonValue value = document.object().value(key);
    return value.isArray() ? value.toArray() : QJsonArray();
}

} // namespace

CloudMusicProvider::CloudMusicProvider(QString settingsPath, QObject* parent)
        : QObject(parent),
          m_settingsPath(std::move(settingsPath)),
          m_cacheDirectory(QDir(m_settingsPath).filePath(QStringLiteral("cache/cloudmusic"))) {
}

void CloudMusicProvider::initialize() {
    loadConfiguration();
    if (!QDir().mkpath(m_cacheDirectory)) {
        emit errorOccurred(tr("Impossibile creare la cache di YouTube Music: %1")
                                   .arg(m_cacheDirectory));
    }
}

bool CloudMusicProvider::loadConfiguration() {
    const QString directory = QDir(m_settingsPath).filePath(QStringLiteral("cloudmusic"));
    if (!QDir().mkpath(directory)) {
        emit errorOccurred(tr("Impossibile creare la cartella di configurazione: %1")
                                   .arg(directory));
        return false;
    }

    const QString configPath =
            QDir(directory).filePath(QStringLiteral("provider_config.json"));
    QFile configFile(configPath);
    if (!configFile.exists()) {
        QFile example(kConfigResource);
        if (!example.open(QIODevice::ReadOnly)) {
            emit errorOccurred(tr("Configurazione d'esempio di YouTube Music non disponibile."));
            return false;
        }
        QSaveFile target(configPath);
        if (!target.open(QIODevice::WriteOnly) ||
                target.write(example.readAll()) < 0 ||
                !target.commit()) {
            emit errorOccurred(tr("Impossibile scrivere la configurazione: %1")
                                       .arg(configPath));
            return false;
        }
    }

    if (!configFile.open(QIODevice::ReadOnly)) {
        emit errorOccurred(tr("Impossibile leggere la configurazione: %1")
                                   .arg(configPath));
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(configFile.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        emit errorOccurred(tr("Configurazione YouTube Music non valida: %1")
                                   .arg(parseError.errorString()));
        return false;
    }
    m_configuration = document.object();
    return true;
}

void CloudMusicProvider::search(const QString& text) {
    startCommand(CommandKind::Search, {{QStringLiteral("{query}"), text}});
}

void CloudMusicProvider::loadPlaylists() {
    startCommand(CommandKind::Playlists, {});
}

void CloudMusicProvider::loadPlaylist(const QString& playlistId) {
    startCommand(CommandKind::PlaylistTracks,
            {{QStringLiteral("{playlist_id}"), playlistId}});
}

QString CloudMusicProvider::prepareTrackForDeck(
        const QString& trackId,
        const QString& sourceUrl) {
    QString outputPath;
    return prepareTrackForDeck(trackId, sourceUrl, &outputPath) ? outputPath : QString();
}

void CloudMusicProvider::startCommand(
        CommandKind kind,
        const QHash<QString, QString>& values) {
    const int key = static_cast<int>(kind);
    const auto cancelProcess = [this](int processKey) {
        if (auto* previous = m_activeProcesses.take(processKey)) {
            disconnect(previous, nullptr, this, nullptr);
            previous->kill();
            previous->deleteLater();
        }
    };
    cancelProcess(key);
    if (kind == CommandKind::Search || kind == CommandKind::PlaylistTracks) {
        cancelProcess(static_cast<int>(kind == CommandKind::Search
                        ? CommandKind::PlaylistTracks
                        : CommandKind::Search));
    }

    const QString keyName = kind == CommandKind::Search
            ? QStringLiteral("search")
            : kind == CommandKind::Playlists
                    ? QStringLiteral("playlists")
                    : QStringLiteral("playlist_tracks");
    const QJsonObject command = m_configuration.value(keyName).toObject();
    const QString program = command.value(QStringLiteral("program")).toString();
    if (program.trimmed().isEmpty()) {
        emit errorOccurred(tr("Configura il comando '%1' in provider_config.json.")
                                   .arg(keyName));
        return;
    }

    auto* process = new QProcess(this);
    m_activeProcesses.insert(key, process);
    connect(process,
            &QProcess::finished,
            this,
            [this, process, kind](int exitCode, QProcess::ExitStatus exitStatus) {
                handleCommandFinished(process, kind, exitCode, exitStatus);
            });
    connect(process, &QProcess::errorOccurred, this,
            [this, process, key, program](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart) {
                    if (m_activeProcesses.value(key) == process) {
                        m_activeProcesses.remove(key);
                    }
                    emit errorOccurred(tr("Avvio del comando '%1' non riuscito: %2")
                                               .arg(program, process->errorString()));
                    process->deleteLater();
                }
            });
    process->start(program, commandArguments(command, values));
}

void CloudMusicProvider::handleCommandFinished(
        QProcess* process,
        CommandKind kind,
        int exitCode,
        QProcess::ExitStatus exitStatus) {
    const int key = static_cast<int>(kind);
    if (m_activeProcesses.value(key) != process) {
        process->deleteLater();
        return;
    }
    m_activeProcesses.remove(key);
    const QByteArray output = process->readAllStandardOutput();
    const QByteArray errorOutput = process->readAllStandardError();
    process->deleteLater();
    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        emit errorOccurred(tr("Comando YouTube Music terminato con errore (%1): %2")
                                   .arg(exitCode)
                                   .arg(QString::fromLocal8Bit(errorOutput).trimmed()));
        return;
    }

    if (kind == CommandKind::Search || kind == CommandKind::PlaylistTracks) {
        QVector<CloudMusicTrack> tracks;
        if (parseTracks(output, &tracks)) {
            emit tracksReady(tracks);
        }
    } else {
        QVector<QPair<QString, QString>> playlists;
        if (parsePlaylists(output, &playlists)) {
            emit playlistsReady(playlists);
        }
    }
}

bool CloudMusicProvider::parseTracks(
        const QByteArray& output,
        QVector<CloudMusicTrack>* tracks) {
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(output, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        emit errorOccurred(tr("Risposta di ricerca JSON non valida: %1")
                                   .arg(parseError.errorString()));
        return false;
    }
    const QJsonArray array = resultArray(document, QStringLiteral("tracks"));
    if (!document.isArray() &&
            !document.object().value(QStringLiteral("tracks")).isArray()) {
        emit errorOccurred(tr("La risposta deve contenere l'array 'tracks'."));
        return false;
    }
    for (const QJsonValue& value : array) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject item = value.toObject();
        CloudMusicTrack track{
                item.value(QStringLiteral("id")).toString(),
                item.value(QStringLiteral("title")).toString(),
                item.value(QStringLiteral("artist")).toString(),
                item.value(QStringLiteral("duration")).toDouble(),
                item.value(QStringLiteral("thumbnail_url")).toString(),
                item.value(QStringLiteral("stream_url")).toString()};
        if (!track.id.isEmpty() && !track.title.isEmpty() && !track.streamUrl.isEmpty()) {
            tracks->append(std::move(track));
        }
    }
    return true;
}

bool CloudMusicProvider::parsePlaylists(const QByteArray& output,
        QVector<QPair<QString, QString>>* playlists) {
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(output, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        emit errorOccurred(tr("Risposta delle playlist JSON non valida: %1")
                                   .arg(parseError.errorString()));
        return false;
    }
    const QJsonArray array = resultArray(document, QStringLiteral("playlists"));
    if (!document.isArray() &&
            !document.object().value(QStringLiteral("playlists")).isArray()) {
        emit errorOccurred(tr("La risposta playlist deve contenere l'array 'playlists'."));
        return false;
    }
    for (const QJsonValue& value : array) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject item = value.toObject();
        const QString id = item.value(QStringLiteral("id")).toString();
        const QString title = item.value(QStringLiteral("title")).toString();
        if (!id.isEmpty() && !title.isEmpty()) {
            playlists->append(qMakePair(id, title));
        }
    }
    return true;
}

bool CloudMusicProvider::prepareTrackForDeck(
        const QString& trackId,
        const QString& sourceUrl,
        QString* outputPath) {
    if (trackId.isEmpty() || sourceUrl.isEmpty() || !outputPath) {
        emit errorOccurred(tr("Identificativo o URL del brano non valido."));
        return false;
    }
    static const QRegularExpression safeId(QStringLiteral("^[A-Za-z0-9_-]+$"));
    if (!safeId.match(trackId).hasMatch()) {
        emit errorOccurred(tr("Identificativo remoto non valido."));
        return false;
    }

    const QJsonObject command = m_configuration.value(QStringLiteral("download")).toObject();
    const QString program = command.value(QStringLiteral("program")).toString();
    if (program.trimmed().isEmpty()) {
        emit errorOccurred(tr("Configura il comando 'download' in provider_config.json."));
        return false;
    }
    const QString extension = command.value(QStringLiteral("extension"))
                                      .toString(QStringLiteral("audio"))
                                      .remove(QLatin1Char('.'));
    static const QRegularExpression safeExtension(QStringLiteral("^[A-Za-z0-9]+$"));
    if (!safeExtension.match(extension).hasMatch()) {
        emit errorOccurred(tr("Estensione audio non valida in provider_config.json."));
        return false;
    }
    const QString filePath = QDir(m_cacheDirectory)
                                     .filePath(QStringLiteral("yt-%1.%2").arg(trackId, extension));
    if (QFileInfo::exists(filePath) && QFileInfo(filePath).size() > 0) {
        *outputPath = filePath;
        return true;
    }

    const QString quality = command.value(QStringLiteral("quality"))
                                    .toString(QStringLiteral("best-audio"));
    const QHash<QString, QString> values{
            {QStringLiteral("{track_id}"), trackId},
            {QStringLiteral("{source_url}"), sourceUrl},
            {QStringLiteral("{output}"), filePath},
            {QStringLiteral("{quality}"), quality}};
    QStringList arguments;
    const QJsonArray commandArguments =
            command.value(QStringLiteral("arguments")).toArray();
    for (const QJsonValue& value : std::as_const(commandArguments)) {
        arguments.append(substituted(value.toString(), values));
    }

    QProcess process;
    process.start(program, arguments);
    if (!process.waitForStarted(5000)) {
        emit errorOccurred(tr("Avvio del comando di download non riuscito: %1")
                                   .arg(process.errorString()));
        return false;
    }
    if (!process.waitForFinished(15 * 60 * 1000)) {
        process.kill();
        process.waitForFinished();
        emit errorOccurred(tr("Download del brano %1 scaduto.").arg(trackId));
        return false;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0 ||
            !QFileInfo::exists(filePath) || QFileInfo(filePath).size() == 0) {
        QFile::remove(filePath);
        emit errorOccurred(tr("Download del brano %1 non riuscito: %2")
                                   .arg(trackId,
                                           QString::fromLocal8Bit(process.readAllStandardError())
                                                   .trimmed()));
        return false;
    }
    *outputPath = filePath;
    return true;
}

QString CloudMusicProvider::cachePathForTrack(const QString& trackId) const {
    const QJsonObject command = m_configuration.value(QStringLiteral("download")).toObject();
    const QString extension = command.value(QStringLiteral("extension"))
                                      .toString(QStringLiteral("audio"))
                                      .remove(QLatin1Char('.'));
    static const QRegularExpression safeId(QStringLiteral("^[A-Za-z0-9_-]+$"));
    static const QRegularExpression safeExtension(QStringLiteral("^[A-Za-z0-9]+$"));
    if (!safeId.match(trackId).hasMatch() ||
            !safeExtension.match(extension).hasMatch()) {
        return {};
    }
    return QDir(m_cacheDirectory)
            .filePath(QStringLiteral("yt-%1.%2").arg(trackId, extension));
}

QStringList CloudMusicProvider::commandArguments(
        const QJsonObject& command,
        const QHash<QString, QString>& values) const {
    QStringList arguments;
    const QJsonArray commandArguments =
            command.value(QStringLiteral("arguments")).toArray();
    for (const QJsonValue& value : std::as_const(commandArguments)) {
        arguments.append(substituted(value.toString(), values));
    }
    return arguments;
}

QString CloudMusicProvider::substituted(
        QString value,
        const QHash<QString, QString>& values) const {
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        value.replace(it.key(), it.value());
    }
    return value;
}
