#include "ui/scrobble_dialog.h"
#include "platform/scrobbler.h"
#include "ui/theme.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace Rootnote {

ScrobbleDialog::ScrobbleDialog(Scrobbler *scrobbler, QWidget *parent, bool embedded)
    : QDialog(parent), scrobbler_(scrobbler)
{
    setWindowTitle(tr("Scrobbling"));
    if (embedded) setWindowFlags(Qt::Widget);
    else setMinimumWidth(460);

    if (!embedded) // inside Settings it takes, and follows, that window's style
    setStyleSheet(Theme::styleSheet()
                  + QStringLiteral(
                        "QPushButton{background:%1;border-radius:6px;padding:6px 14px}"
                        "QPushButton:hover{background:%2}")
                        .arg(Theme::Raised, Theme::PlayingRow));

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(embedded ? 0 : 16, embedded ? 0 : 14, embedded ? 0 : 16, embedded ? 0 : 14);
    outer->setSpacing(10);

    enabled_ = new QCheckBox(tr("Enable scrobbling (nothing is sent while this is off)"), this);
    enabled_->setChecked(scrobbler_->isEnabled());
    outer->addWidget(enabled_);

    auto *form = new QFormLayout;
    form->setSpacing(8);
    lbToken_ = new QLineEdit(scrobbler_->listenBrainzToken(), this);
    lbToken_->setEchoMode(QLineEdit::PasswordEchoOnEdit);
    lbToken_->setPlaceholderText(tr("ListenBrainz user token"));

    lfmKey_ = new QLineEdit(scrobbler_->lastFmApiKey(), this);
    lfmSecret_ = new QLineEdit(scrobbler_->lastFmApiSecret(), this);
    lfmSecret_->setEchoMode(QLineEdit::PasswordEchoOnEdit);
    lfmSession_ = new QLineEdit(scrobbler_->lastFmSessionKey(), this);
    lfmSession_->setEchoMode(QLineEdit::PasswordEchoOnEdit);

    form->addRow(tr("ListenBrainz token"), lbToken_);
    form->addRow(tr("Last.fm API key"), lfmKey_);
    form->addRow(tr("Last.fm API secret"), lfmSecret_);
    form->addRow(tr("Last.fm session key"), lfmSession_);
    outer->addLayout(form);

    status_ = new QLabel(tr("Queued offline scrobbles: %1").arg(scrobbler_->pendingScrobbles().size()), this);
    status_->setObjectName(QStringLiteral("subtitle"));
    outer->addWidget(status_);

    connect(scrobbler_, &Scrobbler::statusMessage, status_, &QLabel::setText);

    auto *connectRow = new QHBoxLayout;
    auto *signIn = new QPushButton(tr("Connect Last.fm…"), this);
    auto *finish = new QPushButton(tr("Finish connecting"), this);
    finish->setEnabled(false);
    connectRow->addWidget(signIn);
    connectRow->addWidget(finish);
    connectRow->addStretch();
    outer->addLayout(connectRow);
    connect(signIn, &QPushButton::clicked, this, [this] {
        saveFields();
        scrobbler_->beginLastFmSignIn();
    });
    connect(finish, &QPushButton::clicked, this, [this] { scrobbler_->finishLastFmSignIn(); });
    connect(scrobbler_, &Scrobbler::lastFmAwaitingApproval, finish, [finish] { finish->setEnabled(true); });
    connect(scrobbler_, &Scrobbler::lastFmConnected, this, [this, finish](const QString &session) {
        lfmSession_->setText(session);
        finish->setEnabled(false);
    });

    auto *buttons = new QHBoxLayout;
    auto *testBtn = new QPushButton(tr("Test connection"), this);
    connect(testBtn, &QPushButton::clicked, this, [this] {
        saveFields();
        scrobbler_->testConnection();
    });
    buttons->addWidget(testBtn);
    buttons->addStretch();
    auto *cancel = new QPushButton(tr("Cancel"), this);
    auto *save = new QPushButton(tr("Save"), this);
    save->setDefault(true);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, [this] {
        saveFields();
        if (isWindow()) accept();
        else status_->setText(tr("Saved"));
    });
    cancel->setVisible(!embedded);
    for (QPushButton *b : {testBtn, signIn, finish, cancel}) b->setAutoDefault(false);
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    outer->addLayout(buttons);
}

void ScrobbleDialog::saveFields()
{
    scrobbler_->setEnabled(enabled_->isChecked());
    scrobbler_->setListenBrainzToken(lbToken_->text());
    scrobbler_->setLastFmCredentials(lfmKey_->text(), lfmSecret_->text(), lfmSession_->text());
}

} // namespace Rootnote
