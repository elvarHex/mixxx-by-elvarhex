#include "library/cloudmusic/cloudmusicfeature.h"

#include <QDebug>
#include <QDir>
#include <QStandardPaths>

#include "library/cloudmusic/cloudmusicprovider.h"
#include "library/cloudmusic/cloudmusictrackmodel.h"
#include "library/cloudmusic/cloudmusicwelcomeview.h"
#include "library/library.h"
#include "library/trackcollectionmanager.h"
#include "library/treeitem.h"
#include "library/treeitemmodel.h"
#include "moc_cloudmusicfeature.cpp"
#include "widget/wlibrary.h"

namespace {

const QString kViewName = QStringLiteral("YOUTUBE_MUSIC_HOME");
const QString kPreferenceGroup = QStringLiteral("[YouTube Music]");
const QString kAuthenticatedKey = QStringLiteral("Authenticated");

} // namespace

YouTubeMusicFeature::YouTubeMusicFeature(Library* library, UserSettingsPointer config)
        : LibraryFeature(library, config, QStringLiteral("youtube")),
          m_sidebarModel(new TreeItemModel(this)),
          m_provider(new CloudMusicProvider(config->getSettingsPath(), this)),
          m_trackModel(new CloudMusicTrackModel(this,
                  library->trackCollectionManager(),
                  m_provider)),
          m_authenticated(config->getValue(
                  ConfigKey(kPreferenceGroup, kAuthenticatedKey), false)) {
    connect(m_provider,
            &CloudMusicProvider::tracksReady,
            m_trackModel,
            &CloudMusicTrackModel::setTracks);
    connect(m_provider,
            &CloudMusicProvider::playlistsReady,
            this,
            &YouTubeMusicFeature::installPlaylists);
    connect(m_provider,
            &CloudMusicProvider::errorOccurred,
            this,
            &YouTubeMusicFeature::showProviderError);
    m_provider->initialize();
    rebuildSidebar();
}

YouTubeMusicFeature::~YouTubeMusicFeature() {
    if (m_browserProcess && m_browserProcess->state() != QProcess::NotRunning) {
        m_browserProcess->terminate();
        m_browserProcess->waitForFinished(3000);
        if (m_browserProcess->state() != QProcess::NotRunning) {
            m_browserProcess->kill();
            m_browserProcess->waitForFinished();
        }
    }
}

QVariant YouTubeMusicFeature::title() {
    return tr("YouTube Music");
}

TreeItemModel* YouTubeMusicFeature::sidebarModel() const {
    return m_sidebarModel;
}

void YouTubeMusicFeature::bindLibraryWidget(
        WLibrary* libraryWidget,
        KeyboardEventFilter*) {
    auto* welcomeView = new CloudMusicWelcomeView();
    m_welcomeView = welcomeView;
    libraryWidget->registerView(kViewName, welcomeView);
    connect(welcomeView,
            &CloudMusicWelcomeView::loginRequested,
            this,
            &YouTubeMusicFeature::startLogin);
    connect(welcomeView,
            &CloudMusicWelcomeView::exploreRequested,
            this,
            &YouTubeMusicFeature::useAsGuest);
    connect(welcomeView,
            &CloudMusicWelcomeView::searchRequested,
            this,
            &YouTubeMusicFeature::showSearchResults);
}

void YouTubeMusicFeature::activate() {
    emit saveModelState();
    if (m_authenticated) {
        m_provider->loadPlaylists();
        m_trackModel->search(QString());
        displayTrackModel();
    } else {
        emit switchToView(kViewName);
    }
}

void YouTubeMusicFeature::activateChild(const QModelIndex& index) {
    const QString action = index.data(TreeItemModel::kDataRole).toString();
    if (action == QStringLiteral("login")) {
        startLogin();
    } else if (action == QStringLiteral("explore")) {
        useAsGuest();
    } else if (action == QStringLiteral("disconnect")) {
        disconnectAccount();
    } else if (action.startsWith(QStringLiteral("playlist:"))) {
        const QString playlistId = action.mid(QStringLiteral("playlist:").size());
        m_trackModel->setPlaylistId(playlistId);
        displayTrackModel();
    } else {
        displayTrackModel();
    }
}

void YouTubeMusicFeature::startLogin() {
    startBrowserProcess();
}

void YouTubeMusicFeature::useAsGuest() {
    m_authenticated = false;
    rebuildSidebar();
    if (m_welcomeView) {
        m_welcomeView->setMessage(tr(
                "Modalità ospite attiva. Cerca brani dalla barra di ricerca."));
    }
    emit switchToView(kViewName);
}

void YouTubeMusicFeature::disconnectAccount() {
    m_authenticated = false;
    m_pConfig->setValue(ConfigKey(kPreferenceGroup, kAuthenticatedKey), false);
    rebuildSidebar();
    emit switchToView(kViewName);
    if (m_welcomeView) {
        m_welcomeView->setMessage(tr("Account disconnesso."));
    }
}

void YouTubeMusicFeature::handleBrowserFinished(
        int,
        QProcess::ExitStatus) {
    m_browserProcess = nullptr;
    m_authenticated = true;
    m_pConfig->setValue(ConfigKey(kPreferenceGroup, kAuthenticatedKey), true);
    rebuildSidebar();
    m_provider->loadPlaylists();
    if (m_welcomeView) {
        m_welcomeView->setMessage(tr("Accesso completato. Caricamento playlist…"));
    }
}

void YouTubeMusicFeature::showSearchResults(const QString& text) {
    m_trackModel->search(text);
    displayTrackModel();
}

void YouTubeMusicFeature::installPlaylists(
        const QVector<QPair<QString, QString>>& playlists) {
    if (!m_authenticated || !m_sidebarModel) {
        return;
    }
    auto root = TreeItem::newRoot(this);
    TreeItem* playlistRoot = root->appendChild(tr("Playlist"), QStringLiteral("playlists"));
    for (const auto& playlist : playlists) {
        playlistRoot->appendChild(playlist.second,
                QStringLiteral("playlist:%1").arg(playlist.first));
    }
    root->appendChild(tr("Disconnetti"), QStringLiteral("disconnect"));
    m_sidebarModel->setRootItem(std::move(root));
}

void YouTubeMusicFeature::showProviderError(const QString& message) {
    qWarning() << "YouTube Music:" << message;
    if (m_welcomeView) {
        m_welcomeView->setMessage(message);
    }
}

void YouTubeMusicFeature::rebuildSidebar() {
    if (!m_sidebarModel) {
        return;
    }
    auto root = TreeItem::newRoot(this);
    if (m_authenticated) {
        root->appendChild(tr("Playlist"), QStringLiteral("playlists"));
        root->appendChild(tr("Disconnetti"), QStringLiteral("disconnect"));
    } else {
        root->appendChild(tr("ACCEDI"), QStringLiteral("login"));
        root->appendChild(tr("Esplora"), QStringLiteral("explore"));
    }
    m_sidebarModel->setRootItem(std::move(root));
}

void YouTubeMusicFeature::displayTrackModel() {
    emit saveModelState();
    emit showTrackModel(m_trackModel);
    emit enableCoverArtDisplay(true);
}

void YouTubeMusicFeature::startBrowserProcess() {
    if (m_browserProcess && m_browserProcess->state() != QProcess::NotRunning) {
        return;
    }
    const QStringList browsers{
            QStringLiteral("google-chrome"),
            QStringLiteral("google-chrome-stable"),
            QStringLiteral("chromium"),
            QStringLiteral("chromium-browser"),
            QStringLiteral("msedge"),
            QStringLiteral("brave"),
            QStringLiteral("brave-browser")};
    QString program;
    for (const QString& browser : browsers) {
        program = QStandardPaths::findExecutable(browser);
        if (!program.isEmpty()) {
            break;
        }
    }
    if (program.isEmpty()) {
        showProviderError(tr("Browser Chromium non trovato (Chrome, Edge o Brave)."));
        return;
    }
    const QString profile = QDir(m_pConfig->getSettingsPath())
                                    .filePath(QStringLiteral("cloudmusic_profile"));
    if (!QDir().mkpath(profile)) {
        showProviderError(tr("Creazione del profilo del browser non riuscita: %1").arg(profile));
        return;
    }
    auto* process = new QProcess(this);
    m_browserProcess = process;
    connect(process,
            qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this,
            [this, process](int exitCode, QProcess::ExitStatus exitStatus) {
                handleBrowserFinished(exitCode, exitStatus);
                process->deleteLater();
            });
    connect(process,
            &QProcess::errorOccurred,
            this,
            [this, process](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart) {
                    m_browserProcess = nullptr;
                    showProviderError(tr("Avvio del browser non riuscito: %1")
                                    .arg(process->errorString()));
                    process->deleteLater();
                }
            });
    process->start(program,
            {QStringLiteral("--app=https://youtube.com"),
                    QStringLiteral("--window-size=480,720"),
                    QStringLiteral("--user-data-dir=") + profile});
}
