#pragma once

#include <QDialog>

class QCheckBox;
class QLabel;
class QLineEdit;

namespace Rootnote {

class Scrobbler;

class ScrobbleDialog final : public QDialog {
    Q_OBJECT

public:
    explicit ScrobbleDialog(Scrobbler *scrobbler, QWidget *parent = nullptr, bool embedded = false);

public:
    // Inside Settings, Escape closes the whole window rather than blanking this page.
    void reject() override
    {
        if (isWindow()) QDialog::reject();
        else window()->close();
    }

private:
    void saveFields();

    Scrobbler *scrobbler_;
    QCheckBox *enabled_ = nullptr;
    QLineEdit *lbToken_ = nullptr;
    QLineEdit *lfmKey_ = nullptr;
    QLineEdit *lfmSecret_ = nullptr;
    QLineEdit *lfmSession_ = nullptr;
    QLabel *status_ = nullptr;
};

} // namespace Rootnote
