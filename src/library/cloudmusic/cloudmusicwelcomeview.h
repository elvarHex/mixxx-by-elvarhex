#pragma once

#include <QWidget>

#include "library/libraryview.h"

class QLabel;

class CloudMusicWelcomeView final : public QWidget, public LibraryView {
    Q_OBJECT
  public:
    explicit CloudMusicWelcomeView(QWidget* parent = nullptr);

    void onShow() override;
    bool hasFocus() const override;
    void setFocus() override;
    void onSearch(const QString& text) override;
    void setMessage(const QString& message);

  signals:
    void loginRequested();
    void exploreRequested();
    void searchRequested(const QString& text);

  private:
    QLabel* m_message;
};
