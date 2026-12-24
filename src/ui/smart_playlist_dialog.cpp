#include "ui/smart_playlist_dialog.h"
#include "ui/theme.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace Rootnote {

SmartPlaylistDialog::SmartPlaylistDialog(const SmartPlaylist &initial, QWidget *parent)
    : QDialog(parent), id_(initial.id)
{
    setWindowTitle(initial.id >= 0 ? tr("Edit smart playlist") : tr("New smart playlist"));
    setMinimumWidth(560);

    setStyleSheet(Theme::styleSheet()
                  + QStringLiteral(
                        "QComboBox,QSpinBox{background:%1;border:1px solid %2;border-radius:6px;padding:4px 8px}"
                        "QPushButton{background:%1;border-radius:6px;padding:6px 12px}"
                        "QPushButton:hover{background:%3}")
                        .arg(Theme::Raised, Theme::Divider, Theme::PlayingRow));

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(16, 14, 16, 14);
    outer->setSpacing(10);

    auto *nameRow = new QHBoxLayout;
    nameRow->addWidget(new QLabel(tr("Name:"), this));
    name_ = new QLineEdit(initial.name, this);
    name_->setPlaceholderText(tr("e.g. Favorite Rock"));
    nameRow->addWidget(name_, 1);
    outer->addLayout(nameRow);

    auto *matchRow = new QHBoxLayout;
    matchRow->addWidget(new QLabel(tr("Match:"), this));
    matchMode_ = new QComboBox(this);
    matchMode_->addItem(tr("All rules (AND)"), true);
    matchMode_->addItem(tr("Any rule (OR)"), false);
    matchMode_->setCurrentIndex(initial.matchAll ? 0 : 1);
    matchRow->addWidget(matchMode_);
    matchRow->addStretch();
    auto *addBtn = new QPushButton(tr("+ Add rule"), this);
    connect(addBtn, &QPushButton::clicked, this, [this] { addRuleRow(); });
    matchRow->addWidget(addBtn);
    outer->addLayout(matchRow);

    rulesLayout_ = new QVBoxLayout;
    rulesLayout_->setSpacing(6);
    outer->addLayout(rulesLayout_);

    if (initial.rules.isEmpty()) addRuleRow();
    else for (const SmartRule &r : initial.rules) addRuleRow(r);

    auto *optsRow = new QHBoxLayout;
    optsRow->addWidget(new QLabel(tr("Sort by:"), this));
    sortBy_ = new QComboBox(this);
    sortBy_->addItem(tr("Default"), int(SortField::Default));
    sortBy_->addItem(tr("Title"), int(SortField::Title));
    sortBy_->addItem(tr("Artist"), int(SortField::Artist));
    sortBy_->addItem(tr("Album"), int(SortField::Album));
    sortBy_->addItem(tr("Year"), int(SortField::Year));
    sortBy_->addItem(tr("Duration"), int(SortField::Duration));
    sortBy_->addItem(tr("Recently added"), int(SortField::RecentlyAdded));
    sortBy_->setCurrentIndex(qBound(0, int(initial.sortBy), sortBy_->count() - 1));
    sortOrder_ = new QComboBox(this);
    sortOrder_->addItem(tr("Ascending"), true);
    sortOrder_->addItem(tr("Descending"), false);
    sortOrder_->setCurrentIndex(initial.ascending ? 0 : 1);
    limit_ = new QSpinBox(this);
    limit_->setRange(0, 10000);
    limit_->setSpecialValueText(tr("Unlimited"));
    limit_->setValue(initial.limit);
    optsRow->addWidget(sortBy_);
    optsRow->addWidget(sortOrder_);
    optsRow->addSpacing(10);
    optsRow->addWidget(new QLabel(tr("Limit:"), this));
    optsRow->addWidget(limit_);
    optsRow->addStretch();
    outer->addLayout(optsRow);

    outer->addStretch();

    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *cancel = new QPushButton(tr("Cancel"), this);
    auto *save = new QPushButton(tr("Save"), this);
    save->setDefault(true);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    outer->addLayout(buttons);
}

void SmartPlaylistDialog::addRuleRow(const SmartRule &rule)
{
    RuleRow row;
    row.widget = new QWidget(this);
    auto *layout = new QHBoxLayout(row.widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    row.field = new QComboBox(row.widget);
    const QList<QPair<QString, QString>> fields = {
        {tr("Title"), QStringLiteral("title")},
        {tr("Artist"), QStringLiteral("artist")},
        {tr("Album"), QStringLiteral("album")},
        {tr("Genre"), QStringLiteral("genre")},
        {tr("Year"), QStringLiteral("year")},
        {tr("Duration (s)"), QStringLiteral("duration")},
        {tr("Favorite"), QStringLiteral("favorite")},
        {tr("Added (days ago)"), QStringLiteral("added_days")},
    };
    for (const auto &f : fields) row.field->addItem(f.first, f.second);
    const int idx = row.field->findData(rule.field);
    if (idx >= 0) row.field->setCurrentIndex(idx);

    row.op = new QComboBox(row.widget);
    row.value = new QLineEdit(rule.value, row.widget);

    auto *removeBtn = new QPushButton(QStringLiteral("×"), row.widget);
    removeBtn->setFixedWidth(30);

    layout->addWidget(row.field);
    layout->addWidget(row.op);
    layout->addWidget(row.value, 1);
    layout->addWidget(removeBtn);

    rulesLayout_->addWidget(row.widget);
    rows_ << row;
    updateOperatorsForRow(rows_.last(), rule.op);

    QWidget *w = row.widget;
    connect(row.field, &QComboBox::currentIndexChanged, this, [this, w] {
        for (RuleRow &r : rows_)
            if (r.widget == w) { updateOperatorsForRow(r); break; }
    });
    connect(removeBtn, &QPushButton::clicked, this, [this, w] {
        if (rows_.size() <= 1) return;
        for (int i = 0; i < rows_.size(); ++i) {
            if (rows_[i].widget == w) {
                rulesLayout_->removeWidget(w);
                w->deleteLater();
                rows_.removeAt(i);
                break;
            }
        }
    });
}

void SmartPlaylistDialog::updateOperatorsForRow(RuleRow &row, const QString &selectOp)
{
    const QString field = row.field->currentData().toString();
    row.op->clear();
    if (field == QLatin1String("favorite")) {
        row.op->addItem(tr("is true"), QStringLiteral("is_true"));
        row.op->addItem(tr("is false"), QStringLiteral("is_false"));
        row.value->hide();
    } else if (field == QLatin1String("year") || field == QLatin1String("duration") || field == QLatin1String("added_days")) {
        row.op->addItem(tr("equals"), QStringLiteral("equals"));
        row.op->addItem(tr("is greater than"), QStringLiteral("gt"));
        row.op->addItem(tr("is less than"), QStringLiteral("lt"));
        row.value->show();
    } else {
        row.op->addItem(tr("contains"), QStringLiteral("contains"));
        row.op->addItem(tr("equals"), QStringLiteral("equals"));
        row.op->addItem(tr("starts with"), QStringLiteral("starts_with"));
        row.value->show();
    }
    const int idx = row.op->findData(selectOp);
    if (idx >= 0) row.op->setCurrentIndex(idx);
}

SmartPlaylist SmartPlaylistDialog::result() const
{
    SmartPlaylist sp;
    sp.id = id_;
    sp.name = name_->text().trimmed().isEmpty() ? tr("Smart playlist") : name_->text().trimmed();
    sp.matchAll = matchMode_->currentData().toBool();
    sp.sortBy = static_cast<SortField>(sortBy_->currentData().toInt());
    sp.ascending = sortOrder_->currentData().toBool();
    sp.limit = limit_->value();
    for (const RuleRow &r : rows_)
        sp.rules << SmartRule{r.field->currentData().toString(), r.op->currentData().toString(), r.value->text().trimmed()};
    return sp;
}

} // namespace Rootnote
