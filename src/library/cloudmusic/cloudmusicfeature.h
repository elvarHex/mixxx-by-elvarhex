#pragma once

#include <QPair>
#include <QPointer>
#include <QProcess>
#include <QVector>

#include "library/libraryfeature.h"

class CloudMusicProvider;
class CloudMusicTrackModel;
class CloudMusicWelcomeView;
class TreeItemModel;
class WLibrary;

class YouTubeMusicFeature final : public LibraryFeature {
    Q_OBJECT
  public:
    YouTubeMusicFeature(Library* library, UserSettingsPointer config);
    ~YouTubeMusicFeature() override;

    QVariant title() override;
    TreeItemModel* sidebarModel() const override;
    void bindLibraryWidget(WLibrary* libraryWidget,
            KeyboardEventFilter* keyboard) override;

  public slots:
    void activate() override;
    void activateChild(const QModelIndex& index) override;

  private slots:
    void startLogin();
    void useAsGuest();
    void disconnectAccount();
    void handleBrowserFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void showSearchResults(const QString& text);
    void installPlaylists(const QVector<QPair<QString, QString>>& playlists);
    void showProviderError(const QString& message);

  private:
    void rebuildSidebar();
    void displayTrackModel();
    void startBrowserProcess();

    QPointer<TreeItemModel> m_sidebarModel;
    CloudMusicProvider* m_provider;
    CloudMusicTrackModel* m_trackModel;
    QPointer<CloudMusicWelcomeView> m_welcomeView;
    QPointer<QProcess> m_browserProcess;
    bool m_authenticated{false};
};
