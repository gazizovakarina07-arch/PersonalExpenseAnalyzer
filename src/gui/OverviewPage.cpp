#include "personal_expense/gui/OverviewPage.h"
#include "personal_expense/gui/CategoryTotalsWidget.h"
#include "personal_expense/application/ReportGenerator.h"
#include "personal_expense/presentation/MoneyFormatter.h"

#include <QComboBox>
#include <QDate>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QVariant>
#include <QVBoxLayout>
#include <algorithm>
#include <exception>
#include <set>
#include <string>
#include <utility>

namespace personal_expense::gui
{
namespace
{
QFrame* makeCard(const QString& title, QLabel*& value, QWidget* parent)
{
    auto* card = new QFrame(parent);
    card->setObjectName("summaryCard");
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(18, 18, 18, 18);
    layout->setSpacing(12);
    auto* caption = new QLabel(title, card);
    caption->setObjectName("cardCaption");
    layout->addWidget(caption);
    value = new QLabel("—", card);
    value->setObjectName("cardValue");
    value->setTextFormat(Qt::PlainText);
    value->setWordWrap(true);
    value->setAccessibleName(title);
    layout->addWidget(value);
    return card;
}

QString money(std::int64_t cents)
{
    // Точное общее форматирование копеек для графического интерфейса.
    return QString::fromStdString(presentation::formatMoney(cents)) + " ₽";
}
}

OverviewPage::OverviewPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(36, 36, 36, 36);
    layout->setSpacing(20);
    auto* heading = new QLabel("Обзор", this);
    heading->setObjectName("pageTitle");
    layout->addWidget(heading);

    auto* periodLayout = new QHBoxLayout;
    previous_ = new QPushButton("‹", this);
    previous_->setAccessibleName("Предыдущий месяц");
    previous_->setToolTip("Предыдущий месяц");
    previous_->setFixedWidth(40);
    periodLayout->addWidget(previous_);
    month_ = new QComboBox(this);
    month_->setObjectName("overviewMonth");
    month_->setAccessibleName("Месяц отчёта");
    const QStringList months{"Январь", "Февраль", "Март", "Апрель", "Май", "Июнь",
        "Июль", "Август", "Сентябрь", "Октябрь", "Ноябрь", "Декабрь"};
    for (int i = 0; i < months.size(); ++i) month_->addItem(months[i], i + 1);
    periodLayout->addWidget(month_);
    year_ = new QSpinBox(this);
    year_->setObjectName("overviewYear");
    year_->setAccessibleName("Год отчёта");
    year_->setRange(1, 9999);
    year_->setValue(QDate::currentDate().year());
    year_->setKeyboardTracking(false);
    periodLayout->addWidget(year_);
    next_ = new QPushButton("›", this);
    next_->setAccessibleName("Следующий месяц");
    next_->setToolTip("Следующий месяц");
    next_->setFixedWidth(40);
    periodLayout->addWidget(next_);
    periodLayout->addStretch();
    layout->addLayout(periodLayout);

    // Счёт отдельной строкой: элементы не сталкиваются при узком окне.
    auto* accountLayout = new QHBoxLayout;
    auto* accountCaption = new QLabel("Счёт:", this);
    accountLayout->addWidget(accountCaption);
    account_ = new QComboBox(this);
    account_->setObjectName("overviewAccount");
    account_->setAccessibleName("Счёт отчёта");
    accountCaption->setBuddy(account_);
    account_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    account_->setMinimumContentsLength(12);
    account_->addItem("Все счета"); // Нет userData: это специальный пункт, а не имя счёта.
    accountLayout->addWidget(account_, 1);
    layout->addLayout(accountLayout);

    auto* cards = new QGridLayout;
    cards->setSpacing(12);
    cards->addWidget(makeCard("Доходы", income_, this), 0, 0);
    cards->addWidget(makeCard("Расходы", expenses_, this), 0, 1);
    cards->addWidget(makeCard("Разница", difference_, this), 0, 2);
    for (int i = 0; i < 3; ++i) cards->setColumnStretch(i, 1);
    layout->addLayout(cards);

    count_ = new QLabel(this);
    count_->setWordWrap(true);
    layout->addWidget(count_);
    auto* explanation = new QLabel("Разница — доходы минус расходы за месяц, а не остаток на счёте.", this);
    explanation->setObjectName("pageDescription");
    explanation->setWordWrap(true);
    layout->addWidget(explanation);
    message_ = new QLabel(this);
    message_->setObjectName("overviewMessage");
    message_->setTextFormat(Qt::PlainText);
    message_->setWordWrap(true);
    layout->addWidget(message_);
    expenseCategories_ = new CategoryTotalsWidget(domain::CategoryType::Expense, this);
    layout->addWidget(expenseCategories_);
    incomeCategories_ = new CategoryTotalsWidget(domain::CategoryType::Income, this);
    layout->addWidget(incomeCategories_);
    layout->addStretch();

    setStyleSheet(R"(
        QFrame#summaryCard { background-color: white; border: 1px solid #e1e7f0; border-radius: 10px; }
        QLabel#cardCaption { background-color: transparent; color: #526078; font-size: 14px; }
        QLabel#cardValue { background-color: transparent; font-size: 22px; font-weight: 600; }
        QComboBox, QSpinBox { background-color: white; padding: 8px; border: 1px solid #cbd5e1; border-radius: 5px; }
        QLabel#overviewMessage { color: #526078; }
    )");

    connect(previous_, &QPushButton::clicked, this, [this] { changeMonth(-1); });
    connect(next_, &QPushButton::clicked, this, [this] { changeMonth(1); });
    connect(month_, &QComboBox::currentIndexChanged, this, [this](int) { periodChanged(); });
    connect(year_, &QSpinBox::valueChanged, this, [this](int) { periodChanged(); });
    connect(account_, &QComboBox::currentIndexChanged, this, [this](int) {
        refreshReport();
        emit filterChanged();
    });
    setTransactions(nullptr);
}

void OverviewPage::setTransactions(const std::vector<domain::Transaction>* transactions)
{
    transactions_ = transactions;
    setEnabled(transactions_ != nullptr);
    if (!transactions_)
    {
        clearValues();
        message_->setText("Сохранённые данные недоступны.");
        return;
    }

    // Заполнение фильтров не должно запускать промежуточные расчёты и запись настроек.
    {
        const QSignalBlocker monthBlocker(month_);
        const QSignalBlocker yearBlocker(year_);
        const QSignalBlocker accountBlocker(account_);
        std::pair<int, int> latest{QDate::currentDate().year(), QDate::currentDate().month()};
        bool havePeriod = false;
        std::set<std::string> accounts;
        for (const auto& t : *transactions_)
        {
            const auto period = std::make_pair(t.date().year(), t.date().month());
            if (!havePeriod || period > latest) latest = period;
            havePeriod = true;
            accounts.insert(t.account().name());
        }

        QSettings settings;
        bool validYear = false, validMonth = false;
        const int savedYear = settings.value("overview/year").toInt(&validYear);
        const int savedMonth = settings.value("overview/month").toInt(&validMonth);
        if (validYear && validMonth && savedYear >= 1 && savedYear <= 9999
            && savedMonth >= 1 && savedMonth <= 12)
            latest = {savedYear, savedMonth};
        year_->setValue(latest.first);
        month_->setCurrentIndex(latest.second - 1);

        account_->clear();
        account_->addItem("Все счета");
        for (const auto& name : accounts)
        {
            const auto text = QString::fromStdString(name);
            account_->addItem(text, text);
        }
        account_->setCurrentIndex(0);
    }
    periodChanged(); // Запоминаем и первый показанный период, даже без ручного выбора.
}

void OverviewPage::changeMonth(int offset)
{
    const QDate selected(year_->value(), month_->currentData().toInt(), 1);
    const QDate target = selected.addMonths(offset);
    if (!target.isValid() || target.year() < 1 || target.year() > 9999) return;
    {
        const QSignalBlocker monthBlocker(month_);
        const QSignalBlocker yearBlocker(year_);
        year_->setValue(target.year());
        month_->setCurrentIndex(target.month() - 1);
    }
    periodChanged(); // Один расчёт после согласованного изменения года и месяца.
}

void OverviewPage::periodChanged()
{
    if (!transactions_) return;
    QSettings settings;
    settings.setValue("overview/year", year_->value());
    settings.setValue("overview/month", month_->currentData().toInt());
    refreshReport();
    emit filterChanged();
}

ViewFilter OverviewPage::filter() const
{
    ViewFilter value{year_->value(), month_->currentData().toInt(), std::nullopt};
    if (account_->currentData().isValid()) value.account = account_->currentData().toString().toStdString();
    return value;
}

void OverviewPage::setFilter(const ViewFilter& value)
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
    if (!transactions_) return;
    QSettings settings;
    settings.setValue("overview/year", year_->value());
    settings.setValue("overview/month", month_->currentData().toInt());
    refreshReport(); // Обновление от таблицы без обратного сигнала.
}

void OverviewPage::clearValues()
{
    income_->setText("—");
    expenses_->setText("—");
    difference_->setText("—");
    count_->clear();
    expenseCategories_->clear();
    incomeCategories_->clear();
}

void OverviewPage::refreshReport()
{
    clearValues(); // При ошибке новые фильтры не должны показывать старые суммы. Сначала убирает прежний результат с экрана.
    if (!transactions_) return;
    const int year = year_->value();
    const int month = month_->currentData().toInt();
    previous_->setEnabled(!(year == 1 && month == 1));
    next_->setEnabled(!(year == 9999 && month == 12));
    try
    {
        const auto account = account_->currentData();
        std::vector<domain::Transaction> selected;
        if (account.isValid())
        {
            const auto name = account.toString().toStdString();
            for (const auto& t : *transactions_)
                if (t.account().name() == name && t.date().year() == year && t.date().month() == month) // Для конкретного счёта отбирает его операции текущего периода.
                    selected.push_back(t);
        }
        const auto report = application::ReportGenerator().generate( // ReportGenerator.cpp получает список, год и месяц и возвращает готовые итоги.
            account.isValid() ? selected : *transactions_, year, month);
        income_->setText(money(report.income)); // Форматирует копейки и меняет надпись дохода; расчёт уже выполнен.
        expenses_->setText(money(report.expenses)); // Показывает положительную общую сумму расходов.
        difference_->setText(money(report.difference)); // Показывает доходы минус расходы, а не банковский остаток.
        count_->setText(QString("Операций за выбранный месяц: %1")
            .arg(static_cast<qulonglong>(report.transactionCount)));
        expenseCategories_->showReport(report); // CategoryTotalsWidget.cpp создаёт строки и полосы расходных категорий.
        incomeCategories_->showReport(report); // Отдельный виджет показывает категории доходов.
        if (transactions_->empty())
            message_->setText("У вас пока нет сохранённых операций.");
        else if (report.transactionCount == 0)
            message_->setText("За выбранный месяц на выбранных счетах операций нет.");
        else
            message_->clear();
    }
    catch (const std::exception&)
    {
        clearValues();
        message_->setText("Не удалось рассчитать отчёт для выбранного периода. "
            "Возможно, итоговая сумма превышает допустимый диапазон.");
    }
}
}
