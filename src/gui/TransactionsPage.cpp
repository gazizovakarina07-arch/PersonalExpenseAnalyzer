#include "personal_expense/gui/TransactionsPage.h"
#include "personal_expense/presentation/MoneyFormatter.h"
#include <QComboBox>
#include <QCheckBox>
#include <QDate>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QShortcut>
#include <QSortFilterProxyModel>
#include <QSpinBox>
#include <QStringList>
#include <QTableView>
#include <QVBoxLayout>
#include <exception>
#include <set>

namespace personal_expense::gui
{
TransactionsPage::TransactionsPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(16);
    auto* title = new QLabel("Операции", this);
    title->setObjectName("pageTitle");
    auto* heading = new QHBoxLayout;
    heading->addWidget(title, 1);
    auto* manageRules = new QPushButton("Управление правилами", this);
    manageRules->setObjectName("manageRulesButton");
    heading->addWidget(manageRules);
    layout->addLayout(heading);
    connect(manageRules, &QPushButton::clicked, this, &TransactionsPage::manageRulesRequested);
    auto* period = new QHBoxLayout;
    previous_ = new QPushButton("‹", this);
    previous_->setAccessibleName("Предыдущий месяц");
    previous_->setFixedWidth(40);
    period->addWidget(previous_);
    month_ = new QComboBox(this);
    month_->setObjectName("transactionsMonth");
    month_->setAccessibleName("Месяц операций");
    const QStringList months{"Январь", "Февраль", "Март", "Апрель", "Май", "Июнь",
        "Июль", "Август", "Сентябрь", "Октябрь", "Ноябрь", "Декабрь"};
    for (int i = 0; i < months.size(); ++i) month_->addItem(months[i], i + 1);
    period->addWidget(month_);
    year_ = new QSpinBox(this);
    year_->setObjectName("transactionsYear");
    year_->setAccessibleName("Год операций");
    year_->setRange(1, 9999);
    year_->setValue(QDate::currentDate().year());
    year_->setKeyboardTracking(false);
    period->addWidget(year_);
    next_ = new QPushButton("›", this);
    next_->setAccessibleName("Следующий месяц");
    next_->setFixedWidth(40);
    period->addWidget(next_);
    period->addStretch();
    layout->addLayout(period);

    auto* filters = new QHBoxLayout;
    account_ = new QComboBox(this);
    account_->setObjectName("transactionsAccount");
    account_->setAccessibleName("Счёт операций");
    account_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    account_->setMinimumContentsLength(8);
    account_->addItem("Все счета");
    filters->addWidget(account_, 1);
    kind_ = new QComboBox(this);
    kind_->setObjectName("transactionsKind");
    kind_->setAccessibleName("Вид операций");
    kind_->addItem("Все операции", static_cast<int>(OperationKind::All));
    kind_->addItem("Доходы", static_cast<int>(OperationKind::Income));
    kind_->addItem("Расходы", static_cast<int>(OperationKind::Expense));
    filters->addWidget(kind_);
    layout->addLayout(filters);

    auto* categoryLayout = new QHBoxLayout;
    auto* categoryLabel = new QLabel("Категория:", this);
    categoryLayout->addWidget(categoryLabel);
    category_ = new QComboBox(this);
    category_->setObjectName("transactionsCategory");
    category_->setAccessibleName("Категория операций");
    category_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    category_->setMinimumContentsLength(12);
    category_->addItem("Все категории", static_cast<int>(CategorySelection::All));
    categoryLabel->setBuddy(category_);
    categoryLayout->addWidget(category_, 1);
    layout->addLayout(categoryLayout);

    auto* review = new QHBoxLayout;
    reviewOnly_ = new QCheckBox("Требуют проверки — все месяцы", this);
    reviewOnly_->setObjectName("duplicatesOnly");
    review->addWidget(reviewOnly_, 1);
    keepDuplicate_ = new QPushButton("Оставить операцию", this);
    keepDuplicate_->setObjectName("keepDuplicate");
    keepDuplicate_->setToolTip("Добавить выбранные возможные повторы как отдельные операции");
    skipDuplicate_ = new QPushButton("Это повтор", this);
    skipDuplicate_->setObjectName("skipDuplicate");
    skipDuplicate_->setToolTip("Пропустить только выбранные ожидающие записи; учтённые операции сохраняются");
    review->addWidget(keepDuplicate_);
    review->addWidget(skipDuplicate_);
    layout->addLayout(review);

    model_ = new TransactionsTableModel(this);
    auto* proxy = new QSortFilterProxyModel(this);
    proxy->setSourceModel(model_);
    proxy->setSortRole(TransactionsTableModel::SortRole);
    proxy->setSortCaseSensitivity(Qt::CaseInsensitive);
    auto* table = new QTableView(this);
    table_ = table;
    table->setObjectName("transactionsTable");
    table->setAccessibleName("Таблица операций");
    table->setModel(proxy); // Таблица показывает строки через сортирующую proxy-модель, связанную с TransactionsTableModel.
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table->setAlternatingRowColors(true);
    table->setWordWrap(false);
    table->setSortingEnabled(true);
    table->sortByColumn(TransactionsTableModel::Date, Qt::DescendingOrder);
    table->horizontalHeader()->setMinimumSectionSize(80);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table->horizontalHeader()->setSectionResizeMode(TransactionsTableModel::Description, QHeaderView::Stretch);
    table->setColumnWidth(TransactionsTableModel::Date, 115);
    table->setColumnWidth(TransactionsTableModel::Amount, 155);
    table->setColumnWidth(TransactionsTableModel::Account, 120);
    table->setColumnWidth(TransactionsTableModel::Category, 145);
    table->setColumnWidth(TransactionsTableModel::Status, 155);
    table->verticalHeader()->setVisible(false);
    auto categoryMenu = [this, table](const QModelIndex& index) {
        if (!index.isValid() || index.data(TransactionsTableModel::PendingRole).toBool()
            || index.column() != TransactionsTableModel::Category) return;
        // Роль прокси возвращает позицию исходной операции даже после сортировки.
        const auto source = index.data(TransactionsTableModel::TransactionIndexRole).toULongLong();
        QMenu menu(table);
        menu.setObjectName("categoryActionsMenu");
        auto* change = menu.addAction("Изменить категорию");
        auto* create = menu.addAction("Создать правило по этой операции");
        auto* action = menu.exec(table->viewport()->mapToGlobal(table->visualRect(index).bottomLeft()));
        if (action == change) emit categoryActionRequested(source, false);
        else if (action == create) emit categoryActionRequested(source, true);
    };
    connect(table, &QTableView::clicked, this, categoryMenu);
    auto* openCategory = new QShortcut(QKeySequence(Qt::Key_Return), table);
    openCategory->setContext(Qt::WidgetWithChildrenShortcut);
    connect(openCategory, &QShortcut::activated, this, [table, categoryMenu] {
        categoryMenu(table->currentIndex());
    });
    layout->addWidget(table, 1);
    auto selectionChanged = [this] {
        const bool available = !selectedDuplicates().isEmpty();
        keepDuplicate_->setEnabled(available);
        skipDuplicate_->setEnabled(available);
    };
    connect(table->selectionModel(), &QItemSelectionModel::selectionChanged, this, selectionChanged);
    connect(model_, &QAbstractItemModel::modelReset, this, selectionChanged);
    connect(reviewOnly_, &QCheckBox::toggled, this, [this] { refresh(); });
    connect(keepDuplicate_, &QPushButton::clicked, this, [this] {
        emit duplicatesActionRequested(selectedDuplicates(), true); // Сигнал в MainWindow.cpp: выбранные ожидающие экземпляры нужно принять.
    });
    connect(skipDuplicate_, &QPushButton::clicked, this, [this] {
        emit duplicatesActionRequested(selectedDuplicates(), false); // Сигнал в MainWindow.cpp: выбранные экземпляры признаны повторами.
    });
    selectionChanged();
    status_ = new QLabel(this);
    status_->setObjectName("transactionsTotals");
    status_->setTextFormat(Qt::PlainText);
    status_->setWordWrap(true);
    layout->addWidget(status_);
    setStyleSheet(R"(
        QPushButton:disabled { background-color: #e2e8f0; color: #64748b; border: 1px solid #cbd5e1; }
        QComboBox, QSpinBox { background-color: white; padding: 8px; border: 1px solid #cbd5e1; border-radius: 5px; }
        QTableView { background-color: white; alternate-background-color: #f0f4fc;
            gridline-color: #e1e7f0; selection-background-color: #e6eeff; selection-color: #17233b; }
        QHeaderView::section { background-color: #eaf0fa; padding: 10px 6px; border: none; font-weight: 600; }
    )");

    auto changed = [this](int) { refresh(); emit filterChanged(); };
    connect(month_, &QComboBox::currentIndexChanged, this, changed);
    connect(year_, &QSpinBox::valueChanged, this, changed);
    connect(account_, &QComboBox::currentIndexChanged, this, changed);
    // Вид операции локален таблице и не влияет на общие итоги обзора.
    connect(kind_, &QComboBox::currentIndexChanged, this, [this](int) { refresh(); });
    // Категория, как и вид, локальна таблице; обзор остаётся общим отчётом месяца/счёта.
    connect(category_, &QComboBox::currentIndexChanged, this, [this](int) { refresh(); });
    connect(previous_, &QPushButton::clicked, this, [this] { changeMonth(-1); });
    connect(next_, &QPushButton::clicked, this, [this] { changeMonth(1); });
    setTransactions(nullptr);
}

ViewFilter TransactionsPage::filter() const
{
    ViewFilter value{year_->value(), month_->currentData().toInt(), std::nullopt};
    if (account_->currentData().isValid()) value.account = account_->currentData().toString().toStdString();
    return value;
}

void TransactionsPage::setTransactions(const std::vector<domain::Transaction>* transactions,
    const std::vector<application::PendingOperation>* pending)
{
    const auto previousFilter = filter();
    const auto previousCategory = categoryFilter();
    transactions_ = transactions;
    pending_ = transactions ? pending : nullptr;
    reviewOnly_->setText(QString("Требуют проверки — все месяцы (%1)")
        .arg(pending_ ? static_cast<qulonglong>(pending_->size()) : 0));
    setEnabled(transactions != nullptr);
    {
        const QSignalBlocker blocker(account_);
        account_->clear();
        account_->addItem("Все счета");
        std::set<std::string> names;
        if (transactions) for (const auto& t : *transactions) names.insert(t.account().name());
        if (pending_) for (const auto& p : *pending_) names.insert(p.transaction.account().name());
        for (const auto& name : names)
        {
            const auto text = QString::fromStdString(name);
            account_->addItem(text, text);
        }
    }
    {
        const QSignalBlocker blocker(category_);
        category_->clear();
        category_->addItem("Все категории", static_cast<int>(CategorySelection::All));
        category_->addItem("Без категории", static_cast<int>(CategorySelection::Uncategorized));
        std::set<std::string> names;
        if (transactions) for (const auto& t : *transactions)
            if (t.hasCategory()) names.insert(t.category()->name());
        if (pending_) for (const auto& p : *pending_)
            if (p.transaction.hasCategory()) names.insert(p.transaction.category()->name());
        // Если последнюю операцию выбранной категории изменили, фильтр остаётся:
        // показываем пустой результат вместо неожиданного сброса на все операции.
        if (previousCategory.selection == CategorySelection::Named) names.insert(previousCategory.name);
        int selected = previousCategory.selection == CategorySelection::Uncategorized ? 1 : 0;
        for (const auto& name : names)
        {
            auto text = QString::fromStdString(name);
            if (name == "Без категории" || name == "Все категории") text += " (название категории)";
            const int index = category_->count();
            category_->addItem(text, static_cast<int>(CategorySelection::Named));
            category_->setItemData(index, QString::fromStdString(name), Qt::UserRole + 1);
            if (previousCategory.selection == CategorySelection::Named && previousCategory.name == name) selected = index;
        }
        category_->setCurrentIndex(selected);
    }
    model_->setTransactions(transactions, pending_);
    setFilter(previousFilter);
}

CategoryFilter TransactionsPage::categoryFilter() const
{
    CategoryFilter value;
    value.selection = static_cast<CategorySelection>(category_->currentData().toInt());
    if (value.selection == CategorySelection::Named)
        value.name = category_->currentData(Qt::UserRole + 1).toString().toStdString();
    return value;
}

void TransactionsPage::showDuplicateReview()
{ reviewOnly_->setChecked(true); }

QList<qulonglong> TransactionsPage::selectedDuplicates() const
{
    QList<qulonglong> indices;
    if (!table_ || !table_->selectionModel()) return indices;
    for (const auto& row : table_->selectionModel()->selectedRows())
        if (row.data(TransactionsTableModel::PendingRole).toBool())
            indices.push_back(row.data(TransactionsTableModel::TransactionIndexRole).toULongLong());
    return indices;
}

void TransactionsPage::setFilter(const ViewFilter& value)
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
    refresh(); // Без сигнала: синхронизация не запускает обратный цикл обновлений.
}

void TransactionsPage::changeMonth(int offset)
{
    auto value = filter();
    const auto target = QDate(value.year, value.month, 1).addMonths(offset);
    if (!target.isValid() || target.year() < 1 || target.year() > 9999) return;
    value.year = target.year();
    value.month = target.month();
    setFilter(value);
    emit filterChanged();
}

void TransactionsPage::refresh()
{
    const auto value = filter();
    const bool review = reviewOnly_->isChecked();
    month_->setEnabled(!review); year_->setEnabled(!review);
    account_->setEnabled(!review); kind_->setEnabled(!review); category_->setEnabled(!review);
    previous_->setEnabled(!review && !(value.year == 1 && value.month == 1));
    next_->setEnabled(!review && !(value.year == 9999 && value.month == 12));
    if (!transactions_)
    {
        status_->setText("Сохранённые данные недоступны. Подробности — в разделе «Обзор».");
        return;
    }
    try
    {
        model_->setReviewOnly(review);
        model_->setFilter(value, static_cast<OperationKind>(kind_->currentData().toInt()), categoryFilter()); // Модель отбирает строки по периоду, счёту, доходу/расходу и категории.
        if (review)
        {
            status_->setText(QString("На проверке: %1. Все месяцы и счета.\n"
                "До решения эти записи не учтены в итогах. Можно выбрать несколько строк (Ctrl / Shift) или все (Ctrl+A).")
                .arg(model_->rowCount()));
            return;
        }
        const auto& totals = model_->totals();
        const auto income = totals.incomeOverflow ? QString("не удалось рассчитать")
            : QString::fromStdString(presentation::formatMoney(totals.income)) + " ₽";
        const auto expenses = totals.expenseOverflow ? QString("не удалось рассчитать")
            : QString::fromStdString(presentation::formatMoney(totals.expenses)) + " ₽";
        int waiting = 0;
        for (int row = 0; row < model_->rowCount(); ++row)
            if (model_->index(row, 0).data(TransactionsTableModel::PendingRole).toBool()) ++waiting;
        status_->setText(QString("Учтено операций по выбранным фильтрам: %1   |   На проверке: %4\nРасходы: %2   |   Доходы: %3")
            .arg(model_->rowCount() - waiting).arg(expenses, income).arg(waiting)
            + (model_->rowCount() == 0 ? "\nОпераций нет." : "")
            + (totals.incomeOverflow || totals.expenseOverflow
                ? "\nИтоговая сумма превышает допустимый диапазон. Список операций доступен." : "")
            + (pending_ && !pending_->empty()
                ? "\nКрасные строки — возможные повторы; в суммы не включены. Выберите строку и решение." : ""));
    }
    catch (const std::exception&)
    {
        model_->setTransactions(nullptr);
        transactions_ = nullptr;
        setEnabled(false);
        status_->setText("Не удалось показать операции. Повторно откройте приложение.");
    }
}
}
