#include "library/cloudmusic/cloudmusicwelcomeview.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include "moc_cloudmusicwelcomeview.cpp"

CloudMusicWelcomeView::CloudMusicWelcomeView(QWidget* parent)
        : QWidget(parent),
          m_message(new QLabel(this)) {
    auto* layout = new QVBoxLayout(this);
    layout->addStretch();

    auto* title = new QLabel(tr("YouTube Music"), this);
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() + 5);
    titleFont.setBold(true);
    title->setFont(titleFont);
    title->setAlignment(Qt::AlignCenter);
    layout->addWidget(title);

    auto* actions = new QHBoxLayout();
    auto* login = new QPushButton(tr("Accedi"), this);
    auto* explore = new QPushButton(tr("Usalo senza account"), this);
    auto* help = new QLabel(QStringLiteral("?"), this);
    help->setToolTip(tr(
            "Non potrai visualizzare le tue playlist personali, ma puoi comunque "
            "cercare brani e usare tutte le funzioni sui deck"));
    help->setAlignment(Qt::AlignCenter);
    help->setFixedSize(18, 18);
    help->setStyleSheet(QStringLiteral(
            "QLabel { border: 1px solid palette(mid); border-radius: 9px; }"));
    actions->addStretch();
    actions->addWidget(login);
    actions->addSpacing(12);
    actions->addWidget(explore);
    actions->addWidget(help);
    actions->addStretch();
    layout->addLayout(actions);

    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    layout->addWidget(m_message);
    layout->addStretch();

    connect(login, &QPushButton::clicked, this, &CloudMusicWelcomeView::loginRequested);
    connect(explore, &QPushButton::clicked, this, &CloudMusicWelcomeView::exploreRequested);
}

void CloudMusicWelcomeView::onShow() {
}

bool CloudMusicWelcomeView::hasFocus() const {
    return QWidget::hasFocus();
}

void CloudMusicWelcomeView::setFocus() {
    QWidget::setFocus();
}

void CloudMusicWelcomeView::onSearch(const QString& text) {
    emit searchRequested(text);
}

void CloudMusicWelcomeView::setMessage(const QString& message) {
    m_message->setText(message);
}
