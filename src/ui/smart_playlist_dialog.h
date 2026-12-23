#pragma once

#include "library/music_library.h"

#include <QDialog>
#include <QVector>

class QComboBox;
class QLineEdit;
class QSpinBox;
class QVBoxLayout;

namespace Rootnote {

class SmartPlaylistDialog final : public QDialog {
    Q_OBJECT

public:
    explicit SmartPlaylistDialog(const SmartPlaylist &initial = {}, QWidget *parent = nullptr);

    SmartPlaylist result() const;

private:
    struct RuleRow {
        QWidget *widget = nullptr;
        QComboBox *field = nullptr;
        QComboBox *op = nullptr;
        QLineEdit *value = nullptr;
    };

    void addRuleRow(const SmartRule &rule = {QStringLiteral("genre"), QStringLiteral("contains"), QString()});
    void updateOperatorsForRow(RuleRow &row, const QString &selectOp = QString());

    int id_ = -1;
    QLineEdit *name_ = nullptr;
    QComboBox *matchMode_ = nullptr;
    QComboBox *sortBy_ = nullptr;
    QComboBox *sortOrder_ = nullptr;
    QSpinBox *limit_ = nullptr;
    QVBoxLayout *rulesLayout_ = nullptr;
    QVector<RuleRow> rows_;
};

} // namespace Rootnote
