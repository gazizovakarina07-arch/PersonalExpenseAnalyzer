#include "personal_expense/gui/BudgetsPage.h"
#include "personal_expense/application/BudgetCalculator.h"
#include "personal_expense/presentation/MoneyFormatter.h"
#include <QBrush>
#include <QColor>
#include <QComboBox>
#include <QDate>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QTableWidget>
#include <QVBoxLayout>
#include <exception>

namespace personal_expense::gui
{
namespace
{
QString money(std::int64_t cents)
{ return QString::fromStdString(presentation::formatMoney(cents)) + " ₽"; }
}

BudgetsPage::BudgetsPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(16);
    auto* heading = new QHBoxLayout;
    auto* title = new QLabel("Бюджеты", this);
    title->setObjectName("pageTitle");
    heading->addWidget(title, 1);
    auto* add = new QPushButton("Добавить бюджет", this);
    add->setObjectName("addBudgetButton");
    heading->addWidget(add);
    layout->addLayout(heading);
    connect(add, &QPushButton::clicked, this, &BudgetsPage::addRequested);

    auto* period = new QHBoxLayout;
    previous_ = new QPushButton("‹", this);
    previous_->setFixedWidth(40);
    previous_->setAccessibleName("Предыдущий месяц");
    period->addWidget(previous_);
    month_ = new QComboBox(this);
    month_->setObjectName("budgetsMonth");
    month_->setAccessibleName("Месяц бюджетов");
    const QStringList months{"Январь", "Февраль", "Март", "Апрель", "Май", "Июнь",
        "Июль", "Август", "Сентябрь", "Октябрь", "Ноябрь", "Декабрь"};
    for (int i = 0; i < months.size(); ++i) month_->addItem(months[i], i + 1);
    period->addWidget(month_);
    year_ = new QSpinBox(this);
    year_->setObjectName("budgetsYear");
    year_->setAccessibleName("Год бюджетов");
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
    auto* hint = new QLabel("Лимиты учитывают расходы по всем счетам. "
        "Выбор отдельного счёта в обзоре или операциях здесь не применяется.", this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    table_ = new QTableWidget(0, 4, this);
    table_->setObjectName("budgetsTable");
    table_->setAccessibleName("Бюджеты выбранного месяца");
    table_->setHorizontalHeaderLabels({"Категория", "Лимит", "Потрачено", "Результат"});
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setAlternatingRowColors(true);
    table_->setWordWrap(false);
    table_->verticalHeader()->hide();
    table_->horizontalHeader()->setMinimumSectionSize(80);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table_->setColumnWidth(1, 140);
    table_->setColumnWidth(2, 140);
    table_->setColumnWidth(3, 210);
    layout->addWidget(table_, 1);

    auto* actions = new QHBoxLayout;
    edit_ = new QPushButton("Изменить лимит", this);
    edit_->setObjectName("editBudgetButton");
    remove_ = new QPushButton("Удалить бюджет", this);
    remove_->setObjectName("removeBudgetButton");
    actions->addWidget(edit_);
    actions->addWidget(remove_);
    actions->addStretch();
    layout->addLayout(actions);
    status_ = new QLabel(this);
    status_->setObjectName("budgetsStatus");
    status_->setWordWrap(true);
    layout->addWidget(status_);

    connect(edit_, &QPushButton::clicked, this, [this] {
        const auto* item = table_->item(table_->currentRow(), 0);
        if (item) emit editRequested(item->data(Qt::UserRole).toULongLong());
    });
    connect(remove_, &QPushButton::clicked, this, [this] {
        const auto* item = table_->item(table_->currentRow(), 0);
        if (item) emit removeRequested(item->data(Qt::UserRole).toULongLong());
    });
    connect(table_, &QTableWidget::cellDoubleClicked, this, [this](int, int) { edit_->click(); });
    connect(table_, &QTableWidget::itemSelectionChanged, this, [this] {
        const bool selected = table_->currentRow() >= 0 && !table_->selectedItems().isEmpty();
        edit_->setEnabled(selected);
        remove_->setEnabled(selected);
    });
    auto changed = [this](int) { refresh(); emit periodChanged(); };
    connect(month_, &QComboBox::currentIndexChanged, this, changed);
    connect(year_, &QSpinBox::valueChanged, this, changed);
    connect(previous_, &QPushButton::clicked, this, [this] { changeMonth(-1); });
    connect(next_, &QPushButton::clicked, this, [this] { changeMonth(1); });

    setStyleSheet(R"(
        QComboBox, QSpinBox { background-color: white; padding: 8px; border: 1px solid #cbd5e1; border-radius: 5px; }
        QTableWidget { background-color: white; alternate-background-color: #f0f4fc;
            gridline-color: #e1e7f0; selection-background-color: #e6eeff; selection-color: #17233b; }
        QHeaderView::section { background-color: #eaf0fa; padding: 10px 6px; border: none; font-weight: 600; }
    )");
    setState(nullptr);
}

int BudgetsPage::year() const { return year_->value(); }
int BudgetsPage::month() const { return month_->currentData().toInt(); }

void BudgetsPage::setState(const application::AppState* state)
{
    state_ = state;
    setEnabled(state != nullptr);
    refresh();
}

void BudgetsPage::setPeriod(int year, int month)
{
    const domain::Date valid(year, month, 1);
    {
        const QSignalBlocker yearBlocker(year_);
        const QSignalBlocker monthBlocker(month_);
        year_->setValue(year);
        month_->setCurrentIndex(month - 1);
    }
    refresh(); // Без обратного сигнала при синхронизации страниц.
}

void BudgetsPage::changeMonth(int offset)
{
    const auto target = QDate(year(), month(), 1).addMonths(offset);
    if (!target.isValid() || target.year() < 1 || target.year() > 9999) return;
    setPeriod(target.year(), target.month());
    emit periodChanged();
}

void BudgetsPage::refresh()
{
    previous_->setEnabled(!(year() == 1 && month() == 1));
    next_->setEnabled(!(year() == 9999 && month() == 12));
    table_->setRowCount(0);
    edit_->setEnabled(false);
    remove_->setEnabled(false);
    if (!state_)
    {
        status_->setText("Сохранённые данные недоступны. Подробности — в разделе «Обзор».");
        return;
    }
    for (std::size_t i = 0; i < state_->budgets.size(); ++i)
    {
        const auto& budget = state_->budgets[i];
        if (budget.year() != year() || budget.month() != month()) continue;
        const int row = table_->rowCount();
        table_->insertRow(row);
        auto* name = new QTableWidgetItem(QString::fromStdString(budget.category().name()));
        name->setData(Qt::UserRole, QVariant::fromValue(static_cast<qulonglong>(i)));
        name->setToolTip(name->text());
        table_->setItem(row, 0, name);
        table_->setItem(row, 1, new QTableWidgetItem(money(budget.limitCents())));
        try
        {
            const auto result = application::BudgetCalculator().calculate(budget, state_->transactions); // BudgetCalculator.cpp считает расходы категории и остаток лимита по всем счетам.
            table_->setItem(row, 2, new QTableWidgetItem(money(result.spentCents)));
            QString text;
            QColor color("#16834b");
            if (result.status == application::BudgetStatus::WithinLimit)
                text = "Осталось: " + money(result.remainingCents);
            else if (result.status == application::BudgetStatus::Exhausted)
            {
                text = "Лимит исчерпан";
                color = QColor("#9a6700");
            }
            else
            {
                text = "Превышение: " + money(result.exceededCents);
                color = QColor("#b42318");
            }
            auto* item = new QTableWidgetItem(text);
            item->setForeground(QBrush(color));
            item->setToolTip(text);
            table_->setItem(row, 3, item);
        }
        catch (const std::exception& e)
        {
            table_->setItem(row, 2, new QTableWidgetItem("—"));
            auto* error = new QTableWidgetItem("Не удалось рассчитать");
            error->setToolTip(QString::fromUtf8(e.what()));
            error->setForeground(QBrush(QColor("#b42318")));
            table_->setItem(row, 3, error);
        }
    }
    status_->setText(table_->rowCount() == 0 ? "На выбранный месяц бюджеты не заданы."
        : QString("Бюджетов за выбранный месяц: %1").arg(table_->rowCount()));
}
}
