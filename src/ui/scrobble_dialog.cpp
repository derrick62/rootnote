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

ScrobbleDialog::ScrobbleDialog(Scrobbler *scrobbler, QWidget *parent)
    : QDialog(parent), scrobbler_(scrobbler)
{
    setWindowTitle(tr("Scrobbling"));
    setMinimumWidth(460);

    setStyleSheet(Theme::styleSheet()
                  + QStringLiteral(
                        "QPushButton{background:%1;border-radius:6px;padding:6px 14px}"
                        "QPushButton:hover{background:%2}")
                        .arg(Theme::Raised, Theme::PlayingRow));

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(16, 14, 16, 14);
    outer->setSpacing(10);

    enabled_ = new QCheckBox(tr("Enable scrobbling (opt-in; zero network traffic when off)"), this);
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
        accept();
    });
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
