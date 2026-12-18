#include "personal_expense/gui/UnusualExpensesPage.h"
#include "personal_expense/application/UnusualExpenseDetector.h"
#include "personal_expense/presentation/MoneyFormatter.h"
#include <QComboBox>
#include <QDate>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QStringList>
#include <QTableView>
#include <QVBoxLayout>
#include <exception>
#include <set>

namespace personal_expense::gui
{
namespace
{
constexpr int SortRole = Qt::UserRole + 1;
QString money(std::int64_t cents)
{ return QString::fromStdString(presentation::formatMoney(cents)) + " ₽"; }
}

UnusualExpensesPage::UnusualExpensesPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(16);
    auto* title = new QLabel("Необычные расходы", this);
    title->setObjectName("pageTitle");
    layout->addWidget(title);
    auto* period = new QHBoxLayout;
    previous_ = new QPushButton("‹", this);
    previous_->setFixedWidth(40);
    previous_->setAccessibleName("Предыдущий месяц");
    period->addWidget(previous_);
    month_ = new QComboBox(this);
    month_->setObjectName("unusualMonth");
    month_->setAccessibleName("Месяц необычных расходов");
    const QStringList months{"Январь", "Февраль", "Март", "Апрель", "Май", "Июнь",
        "Июль", "Август", "Сентябрь", "Октябрь", "Ноябрь", "Декабрь"};
    for (int i = 0; i < months.size(); ++i) month_->addItem(months[i], i + 1);
    period->addWidget(month_);
    year_ = new QSpinBox(this);
    year_->setObjectName("unusualYear");
    year_->setAccessibleName("Год необычных расходов");
    year_->setRange(1, 9999);
    year_->setValue(QDate::currentDate().year());
    year_->setKeyboardTracking(false);
    period->addWidget(year_);
    next_ = new QPushButton("›", this);
    next_->setFixedWidth(40);
    next_->setAccessibleName("Следующий месяц");
    period->addWidget(next_);
    period->addStretch();
    layout->addLayout(period);

    auto* accounts = new QHBoxLayout;
    accounts->addWidget(new QLabel("Счёт:", this));
    account_ = new QComboBox(this);
    account_->setObjectName("unusualAccount");
    account_->setAccessibleName("Счёт необычных расходов");
    account_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    account_->setMinimumContentsLength(12);
    account_->addItem("Все счета");
    accounts->addWidget(account_, 1);
    layout->addLayout(accounts);
    auto* hint = new QLabel("Проверяем расходы больше "
        + money(static_cast<std::int64_t>(application::UnusualExpenseDetector::thresholdCents))
        + " и покупки, необычно крупные для своей категории. "
        "Сравнение — с другими покупками выбранного месяца и счёта. Это повод проверить расход.", this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    model_ = new QStandardItemModel(0, 6, this);
    model_->setHorizontalHeaderLabels({"Дата", "Описание", "Сумма расхода", "Счёт", "Категория", "Причина"});
    auto* proxy = new QSortFilterProxyModel(this);
    proxy->setSourceModel(model_);
    proxy->setSortRole(SortRole);
    auto* table = new QTableView(this);
    table->setObjectName("unusualTable");
    table->setAccessibleName("Найденные необычные расходы");
    table->setModel(proxy);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->setWordWrap(false);
    table->setSortingEnabled(true);
    table->sortByColumn(0, Qt::DescendingOrder);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setMinimumSectionSize(80);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    table->setColumnWidth(0, 110);
    table->setColumnWidth(1, 170);
    table->setColumnWidth(2, 150);
    table->setColumnWidth(3, 110);
    table->setColumnWidth(4, 130);
    layout->addWidget(table, 1);
    details_ = new QLabel(this);
    details_->setObjectName("unusualDetails");
    details_->setTextFormat(Qt::PlainText);
    details_->setWordWrap(true);
    layout->addWidget(details_);
    connect(table->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
        [this](const QModelIndex& current, const QModelIndex&) {
            details_->setText(current.isValid() ? current.sibling(current.row(), 5).data().toString() : QString());
        });
    status_ = new QLabel(this);
    status_->setObjectName("unusualStatus");
    status_->setTextFormat(Qt::PlainText);
    status_->setWordWrap(true);
    layout->addWidget(status_);
    setStyleSheet(R"(
        QComboBox, QSpinBox { background-color: white; padding: 8px; border: 1px solid #cbd5e1; border-radius: 5px; }
        QTableView { background-color: white; alternate-background-color: #f0f4fc;
            gridline-color: #e1e7f0; selection-background-color: #e6eeff; selection-color: #17233b; }
        QHeaderView::section { background-color: #eaf0fa; padding: 10px 6px; border: none; font-weight: 600; }
    )");
    auto changed = [this](int) { refresh(); emit filterChanged(); };
    connect(month_, &QComboBox::currentIndexChanged, this, changed);
    connect(year_, &QSpinBox::valueChanged, this, changed);
    connect(account_, &QComboBox::currentIndexChanged, this, changed);
    connect(previous_, &QPushButton::clicked, this, [this] { changeMonth(-1); });
    connect(next_, &QPushButton::clicked, this, [this] { changeMonth(1); });
    setTransactions(nullptr);
}

ViewFilter UnusualExpensesPage::filter() const
{
    ViewFilter value{year_->value(), month_->currentData().toInt(), std::nullopt};
    if (account_->currentData().isValid()) value.account = account_->currentData().toString().toStdString();
    return value;
}

void UnusualExpensesPage::setTransactions(const std::vector<domain::Transaction>* transactions)
{
    const auto selected = filter();
    transactions_ = transactions;
    setEnabled(transactions != nullptr);
    {
        const QSignalBlocker blocker(account_);
        account_->clear();
        account_->addItem("Все счета");
        std::set<std::string> names;
        if (transactions) for (const auto& t : *transactions) names.insert(t.account().name());
        for (const auto& name : names)
        {
            const auto text = QString::fromStdString(name);
            account_->addItem(text, text);
        }
    }
    setFilter(selected);
}

void UnusualExpensesPage::setFilter(const ViewFilter& value)
{
    const domain::Date valid(value.year, value.month, 1);
    {
        const QSignalBlocker monthBlocker(month_);
        const QSignalBlocker yearBlocker(year_);
        const QSignalBlocker accountBlocker(account_);
        year_->setValue(value.year);
        month_->setCurrentIndex(value.month - 1);
        const int accountIndex = value.account ? account_->findData(QString::fromStdString(*value.account)) : 0;
        account_->setCurrentIndex(accountIndex >= 0 ? accountIndex : 0);
    }
    refresh();
}

void UnusualExpensesPage::changeMonth(int offset)
{
    auto value = filter();
    const auto target = QDate(value.year, value.month, 1).addMonths(offset);
    if (!target.isValid() || target.year() < 1 || target.year() > 9999) return;
    value.year = target.year();
    value.month = target.month();
    setFilter(value);
    emit filterChanged();
}

void UnusualExpensesPage::refresh()
{
    model_->removeRows(0, model_->rowCount());
    details_->clear();
    const auto selected = filter();
    previous_->setEnabled(!(selected.year == 1 && selected.month == 1));
    next_->setEnabled(!(selected.year == 9999 && selected.month == 12));
    if (!transactions_)
    {
        status_->setText("Сохранённые данные недоступны. Подробности — в разделе «Обзор».");
        return;
    }
    try
    {
        std::vector<domain::Transaction> narrowed;
        if (selected.account)
            for (const auto& t : *transactions_)
                if (t.account().name() == *selected.account && t.date().year() == selected.year && t.date().month() == selected.month)
                    narrowed.push_back(t);
        const auto& operations = selected.account ? narrowed : *transactions_;
        const auto result = application::UnusualExpenseDetector().analyze(operations, selected.year, selected.month); // Детектор возвращает предупреждения по порогу и медиане; покупки не изменяет.
        for (const auto& finding : result.expenses)
        {
            const auto& t = operations[finding.transactionIndex];
            QStringList reasons;
            if (finding.aboveThreshold)
                reasons << "Сумма больше " + money(static_cast<std::int64_t>(application::UnusualExpenseDetector::thresholdCents));
            if (finding.aboveCategoryMedian)
            {
                // При срабатывании этого условия медиана меньше суммы / 3 и помещается в int64_t.
                const auto median = QString::fromStdString(presentation::formatMoney(static_cast<std::int64_t>(finding.medianCents)))
                    + (finding.medianHalfCent ? "5" : "") + " ₽";
                reasons << "Более чем в 3 раза выше медианы других покупок категории (" + median
                    + "), разница не меньше 1 000 ₽";
            }
            const QString category = !t.hasCategory() ? "Без категории"
                : QString::fromStdString(t.category()->name())
                    + (t.category()->name() == "Без категории" ? " (название категории)" : "");
            const QStringList values{QString::fromStdString(t.date().toIsoString()), QString::fromStdString(t.description()),
                money(t.amountCents()).mid(1), QString::fromStdString(t.account().name()), category, reasons.join("; ")};
            QList<QStandardItem*> row;
            for (const auto& text : values)
            {
                auto* item = new QStandardItem(text);
                item->setData(text, SortRole);
                item->setToolTip(text);
                row.append(item);
            }
            const auto amount = static_cast<std::uint64_t>(-(t.amountCents() + 1)) + 1;
            row[2]->setData(QVariant::fromValue(static_cast<qulonglong>(amount)), SortRole);
            row[2]->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            model_->appendRow(row);
        }
        QString summary = result.expenses.empty() ? "По выбранным условиям необычных расходов не найдено."
            : QString("Найдено расходов: %1. Выберите строку, чтобы прочитать причину полностью.")
                .arg(static_cast<qulonglong>(result.expenses.size()));
        if (result.insufficientHistory)
            summary += QString("\nДля %1 расходов недостаточно других покупок категории для сравнения (нужно минимум 5).")
                .arg(static_cast<qulonglong>(result.insufficientHistory));
        if (result.withoutCategory)
            summary += QString("\nДля %1 расходов без категории проверяется только фиксированный порог.")
                .arg(static_cast<qulonglong>(result.withoutCategory));
        status_->setText(summary);
    }
    catch (const std::exception&)
    {
        model_->removeRows(0, model_->rowCount());
        details_->clear();
        status_->setText("Не удалось проанализировать расходы за выбранный период.");
    }
}
}
