#include "personal_expense/gui/MainWindow.h"
#include "personal_expense/gui/OverviewPage.h"
#include "personal_expense/gui/TransactionsPage.h"
#include "personal_expense/gui/CategoryDialog.h"
#include "personal_expense/gui/RulesDialog.h"
#include "personal_expense/gui/ImportErrorsDialog.h"
#include "personal_expense/gui/ExportDialog.h"
#include "personal_expense/gui/BudgetsPage.h"
#include "personal_expense/gui/BudgetDialog.h"
#include "personal_expense/gui/UnusualExpensesPage.h"
#include "personal_expense/application/BudgetEditor.h"
#include "personal_expense/application/OperationEditor.h"
#include "personal_expense/application/StatementImportService.h"
#include "personal_expense/infrastructure/AppPaths.h"
#include "personal_expense/infrastructure/SqliteStorage.h"

#include <QHBoxLayout>
#include <QFrame>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QWidget>
#include <exception>
#include <filesystem>

namespace personal_expense::gui
{
MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent)
{
    setWindowTitle("Анализатор расходов");
    resize(1100, 720);
    setMinimumSize(720, 480);

    // Центральный виджет принадлежит окну; Qt освободит дочерние элементы.
    auto* central = new QWidget(this);
    auto* mainLayout = new QHBoxLayout(central);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Левая область содержит постоянное меню навигации.
    auto* sidebar = new QWidget(central);
    sidebar->setObjectName("sidebar");
    sidebar->setFixedWidth(240);
    auto* sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(16, 28, 16, 20);
    sidebarLayout->setSpacing(24);

    auto* brand = new QLabel("Личные\nфинансы", sidebar);
    brand->setObjectName("brand");
    sidebarLayout->addWidget(brand);

    auto* navigation = new QListWidget(sidebar);
    navigation_ = navigation;
    navigation->setObjectName("navigation");
    navigation->setAccessibleName("Разделы приложения");
    navigation->setWordWrap(true);
    navigation->addItems({"Обзор", "Операции", "Бюджеты", "Необычные расходы"});
    sidebarLayout->addWidget(navigation, 1);

    auto* privacy = new QLabel("Ваши финансы —\nна вашем компьютере", sidebar);
    privacy->setObjectName("privacyNote");
    privacy->setWordWrap(true);
    sidebarLayout->addWidget(privacy);
    mainLayout->addWidget(sidebar);

    // Номер страницы соответствует номеру пункта меню: 0 — обзор, 1 — операции и т.д.
    auto* pages = new QStackedWidget(central);
    pages->setObjectName("pages");

    // Обзор — самостоятельная страница. Прокрутка сохраняет доступность в узком окне.
    auto* overviewContent = new QWidget(pages);
    auto* overviewLayout = new QVBoxLayout(overviewContent);
    overviewLayout->setContentsMargins(0, 0, 0, 16);
    overviewLayout->setSpacing(16);
    overview_ = new OverviewPage(overviewContent);
    overviewLayout->addWidget(overview_, 1);
    dataStatus_ = new QLabel("Открываем сохранённые данные…", overviewContent);
    dataStatus_->setObjectName("dataStatus");
    dataStatus_->setAlignment(Qt::AlignCenter);
    dataStatus_->setWordWrap(true);
    dataStatus_->setTextFormat(Qt::RichText);
    dataStatus_->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    connect(dataStatus_, &QLabel::linkActivated, this, [this] {
        navigation_->setCurrentRow(1);
        transactionsPage_->showDuplicateReview();
    });
    overviewLayout->addWidget(dataStatus_);

    auto* actions = new QHBoxLayout;
    actions->addStretch();
    retryButton_ = new QPushButton("Повторить загрузку", overviewContent);
    retryButton_->hide();
    actions->addWidget(retryButton_);
    errorDetailsButton_ = new QPushButton("Подробности ошибки", overviewContent);
    errorDetailsButton_->hide();
    actions->addWidget(errorDetailsButton_);
    actions->addStretch();
    overviewLayout->addLayout(actions);
    auto* overviewScroll = new QScrollArea(pages);
    overviewScroll->setWidgetResizable(true);
    overviewScroll->setFrameShape(QFrame::NoFrame);
    overviewScroll->setWidget(overviewContent);
    pages->addWidget(overviewScroll);
    transactionsPage_ = new TransactionsPage(pages);
    pages->addWidget(transactionsPage_);
    budgetsPage_ = new BudgetsPage(pages);
    unusualPage_ = new UnusualExpensesPage(pages);
    connect(overview_, &OverviewPage::filterChanged, this, [this] {
        transactionsPage_->setFilter(overview_->filter());
        const auto period = overview_->filter();
        budgetsPage_->setPeriod(period.year, period.month);
        unusualPage_->setFilter(period);
    });
    connect(transactionsPage_, &TransactionsPage::filterChanged, this, [this] {
        overview_->setFilter(transactionsPage_->filter());
        const auto period = transactionsPage_->filter();
        budgetsPage_->setPeriod(period.year, period.month);
        unusualPage_->setFilter(period);
    });
    connect(budgetsPage_, &BudgetsPage::periodChanged, this, [this] {
        auto filter = overview_->filter(); // Счёт обзора сохраняется, но к бюджету не применяется.
        filter.year = budgetsPage_->year();
        filter.month = budgetsPage_->month();
        overview_->setFilter(filter);
        transactionsPage_->setFilter(filter);
        unusualPage_->setFilter(filter);
    });
    pages->addWidget(budgetsPage_);
    pages->addWidget(unusualPage_);
    connect(unusualPage_, &UnusualExpensesPage::filterChanged, this, [this] {
        const auto filter = unusualPage_->filter();
        overview_->setFilter(filter);
        transactionsPage_->setFilter(filter);
        budgetsPage_->setPeriod(filter.year, filter.month);
    });
    // Общая панель доступна из любого раздела, даже при пустой базе.
    auto* right = new QWidget(central);
    auto* rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    auto* toolbar = new QHBoxLayout;
    toolbar->setContentsMargins(24, 16, 24, 0);
    toolbar->addStretch();
    exportButton_ = new QPushButton("Экспортировать CSV", right);
    exportButton_->setObjectName("exportStatementButton");
    toolbar->addWidget(exportButton_);
    importErrorsButton_ = new QPushButton("Ошибки выписки", right);
    importErrorsButton_->setObjectName("importErrorsButton");
    importErrorsButton_->hide();
    toolbar->addWidget(importErrorsButton_);
    importButton_ = new QPushButton("Импортировать выписку", right);
    importButton_->setObjectName("importStatementButton");
    toolbar->addWidget(importButton_);
    rightLayout->addLayout(toolbar);
    rightLayout->addWidget(pages, 1);
    mainLayout->addWidget(right, 1);
    setCentralWidget(central);

    // Сигнал выбора строки вызывает переключение страницы. Доступно и с клавиатуры.
    connect(navigation, &QListWidget::currentRowChanged,
        pages, &QStackedWidget::setCurrentIndex);
    navigation->setCurrentRow(0);
    connect(transactionsPage_, &TransactionsPage::categoryActionRequested, this, &MainWindow::editCategory);
    connect(transactionsPage_, &TransactionsPage::manageRulesRequested, this, &MainWindow::manageRules);
    connect(transactionsPage_, &TransactionsPage::duplicatesActionRequested, this, &MainWindow::resolveDuplicates);
    connect(importButton_, &QPushButton::clicked, this, &MainWindow::importStatement); // Связывает клик с методом ниже; импорт выполняется при клике, не при connect().
    connect(exportButton_, &QPushButton::clicked, this, &MainWindow::exportStatement); // Клик запускает выбор параметров и создание новой CSV-копии.
    connect(importErrorsButton_, &QPushButton::clicked, this, &MainWindow::showImportErrors);
    connect(budgetsPage_, &BudgetsPage::addRequested, this, [this] { saveBudget(); });
    connect(budgetsPage_, &BudgetsPage::editRequested, this, [this](qulonglong index) {
        if (state_ && index < state_->budgets.size())
            saveBudget(&state_->budgets[static_cast<std::size_t>(index)]);
    });
    connect(budgetsPage_, &BudgetsPage::removeRequested, this, &MainWindow::removeBudget);

    connect(retryButton_, &QPushButton::clicked, this, &MainWindow::loadSavedData);
    connect(errorDetailsButton_, &QPushButton::clicked, this, [this] {
        QMessageBox message(QMessageBox::Warning, "Не удалось открыть данные",
            "Сохранённые данные не удалось прочитать. Попробуйте повторить загрузку.",
            QMessageBox::Ok, this);
        message.setDetailedText(loadError_);
        message.exec();
    });

    setStyleSheet(R"(
        QMainWindow, QWidget { background-color: #f5f7fb; color: #17233b; }
        QWidget#sidebar { background-color: white; border-right: 1px solid #e1e7f0; }
        QLabel#brand { background-color: transparent; font-size: 22px; font-weight: 600; color: #2563eb; }
        QLabel#privacyNote { background-color: transparent; font-size: 12px; color: #526078; }
        QListWidget#navigation { background-color: transparent; border: none; font-size: 14px; }
        QListWidget#navigation::item { padding: 14px 12px; margin-bottom: 6px; border-radius: 6px; }
        QListWidget#navigation::item:hover { background-color: #f0f4fc; }
        QListWidget#navigation::item:selected { background-color: #e6eeff; color: #174ab8; }
        QLabel#pageTitle { font-size: 28px; font-weight: 600; }
        QLabel#pageDescription { font-size: 14px; color: #526078; }
        QLabel#pagePlaceholder { font-size: 15px; color: #526078; }
        QLabel#dataStatus { font-size: 17px; color: #17233b; }
        QPushButton { background-color: #2563eb; color: white; border: 1px solid #2563eb;
            border-radius: 6px; padding: 10px 16px; }
        QPushButton:hover { background-color: #1d4ed8; }
        QPushButton:focus { border: 2px solid #17233b; }
    )");

    loadSavedData();
}

void MainWindow::exportStatement()
{
    if (!state_) return;
    // Общий месяц и счёт синхронизированы между страницами. База не записывается.
    ExportDialog dialog(state_->transactions, overview_->filter(), this);
    if (dialog.exec() == QDialog::Accepted)
        statusBar()->showMessage(QString("Экспортировано операций: %1. Файл: %2")
            .arg(static_cast<qulonglong>(dialog.exportedCount()))
            .arg(QFileInfo(dialog.exportedPath()).fileName()), 15000);
}

void MainWindow::loadSavedData()
{
    // Состояние ошибки не подменяем успешной загрузкой пустой базы.
    overview_->setTransactions(nullptr); // Убрать ссылку до уничтожения прежнего снимка.
    transactionsPage_->setTransactions(nullptr);
    budgetsPage_->setState(nullptr);
    unusualPage_->setTransactions(nullptr);
    state_.reset();
    loadError_.clear();
    importButton_->setEnabled(false);
    exportButton_->setEnabled(false);
    dataStatus_->clear();
    dataStatus_->hide();
    retryButton_->hide();
    errorDetailsButton_->hide();
    try
    {
        const auto database = infrastructure::defaultDatabasePath();
        if (!std::filesystem::exists(database))
        {
            state_.emplace();
            budgetsPage_->setState(&*state_);
            unusualPage_->setTransactions(&state_->transactions);
            transactionsPage_->setTransactions(&state_->transactions, &state_->pending);
            overview_->setTransactions(&state_->transactions);
            importButton_->setEnabled(true);
            exportButton_->setEnabled(true);
            return; // Не создаём ни папку, ни новую базу при просмотре.
        }

        // load() открывает SQLite только для чтения и проверяет схему и данные.
        state_ = infrastructure::SqliteStorage(database).load(); // SqliteStorage.cpp восстанавливает операции, правила, бюджеты и историю в AppState.
        budgetsPage_->setState(&*state_);
        unusualPage_->setTransactions(&state_->transactions);
        transactionsPage_->setTransactions(&state_->transactions, &state_->pending);
        overview_->setTransactions(&state_->transactions);
        importButton_->setEnabled(true);
        exportButton_->setEnabled(true);

        updateDuplicateStatus();
    }
    catch (const std::exception& error)
    {
        overview_->setTransactions(nullptr);
        transactionsPage_->setTransactions(nullptr);
        budgetsPage_->setState(nullptr);
        unusualPage_->setTransactions(nullptr);
        state_.reset();
        exportButton_->setEnabled(false);
        importButton_->setEnabled(false);
        loadError_ = QString::fromUtf8(error.what());
        dataStatus_->setText("Не удалось открыть сохранённые данные.\n"
            "Попробуйте повторить загрузку.");
        dataStatus_->show();
        retryButton_->show();
        errorDetailsButton_->show();
    }
}

void MainWindow::refreshViews()
{
    if (!state_) return;
    const auto selected = transactionsPage_->filter();
    budgetsPage_->setState(&*state_);
    unusualPage_->setTransactions(&state_->transactions);
    transactionsPage_->setTransactions(&state_->transactions, &state_->pending);
    overview_->setTransactions(&state_->transactions); // Обзор получает принятые операции; ожидающие pending в его отчёт не передаются.
    // Восстановить общий счёт, который setTransactions по умолчанию сбрасывает.
    overview_->setFilter(selected);
    transactionsPage_->setFilter(selected);
    budgetsPage_->setPeriod(selected.year, selected.month);
    unusualPage_->setFilter(selected);
    updateDuplicateStatus();
}

void MainWindow::updateDuplicateStatus()
{
    if (!state_) return;
    dataStatus_->setText(state_->pending.empty() ? QString() :
        QString("<a href=\"review\">Проверить возможные повторы: %1</a>")
            .arg(static_cast<qulonglong>(state_->pending.size())));
    dataStatus_->setVisible(!state_->pending.empty());
}

void MainWindow::resolveDuplicates(QList<qulonglong> indices, bool keep)
{
    if (!state_ || indices.isEmpty()) return;
    try
    {
        std::vector<std::size_t> selected;
        for (const auto index : indices)
        {
            if (index >= state_->pending.size()) throw std::invalid_argument("Операция не найдена");
            selected.push_back(static_cast<std::size_t>(index));
        }
        infrastructure::SqliteStorage storage(infrastructure::defaultDatabasePath());
        application::OperationEditor::resolveDuplicates(*state_, selected, keep, storage); // OperationEditor.cpp применяет решение к выбранным экземплярам и сохраняет состояние.
    }
    catch (const std::exception& e)
    {
        QMessageBox message(QMessageBox::Warning, "Не удалось сохранить решение",
            "Решение не сохранено. Прежние данные оставлены без изменений.", QMessageBox::Ok, this);
        message.setDetailedText(QString::fromUtf8(e.what())); message.exec();
        return;
    }
    refreshViews();
    statusBar()->showMessage(keep ? "Выбранные операции добавлены." : "Выбранные повторы пропущены.");
}

void MainWindow::editCategory(qulonglong sourceIndex, bool createRule)
{
    if (!state_ || sourceIndex >= state_->transactions.size()) return;
    const auto index = static_cast<std::size_t>(sourceIndex);
    const auto& operation = state_->transactions[index];
    try
    {
        CategoryDialog dialog(QString::fromStdString(operation.description()),
            operation.isIncome() ? domain::CategoryType::Income : domain::CategoryType::Expense,
            *state_, operation.category(), createRule ? CategoryDialogMode::CreateRule
                : CategoryDialogMode::SingleOperation, this);
        if (dialog.exec() != QDialog::Accepted) return;
        infrastructure::SqliteStorage storage(infrastructure::defaultDatabasePath());
        if (createRule)
            application::OperationEditor::createExactRule(*state_, index, *dialog.selectedCategory(), storage); // Меняет текущую категорию и создаёт точное правило для следующих операций.
        else
            application::OperationEditor::changeCategory(*state_, index, dialog.selectedCategory(), storage); // Меняет только выбранную операцию; новое правило не создаётся.
    }
    catch (const std::exception& e)
    {
        QMessageBox message(QMessageBox::Warning, "Не удалось сохранить изменение",
            "Категория и правило не изменены. Попробуйте ещё раз.", QMessageBox::Ok, this);
        message.setDetailedText(QString::fromUtf8(e.what()));
        message.exec();
        return;
    }
    refreshViews();
}

void MainWindow::manageRules()
{
    if (!state_) return;
    RulesDialog dialog(*state_, [this](std::size_t index, domain::Category category) {
        infrastructure::SqliteStorage storage(infrastructure::defaultDatabasePath());
        application::OperationEditor::changeRuleCategory(*state_, index, std::move(category), storage);
        refreshViews();
    }, [this](std::size_t index) {
        infrastructure::SqliteStorage storage(infrastructure::defaultDatabasePath());
        application::OperationEditor::removeRule(*state_, index, storage);
        refreshViews();
    }, this);
    dialog.exec();
}

void MainWindow::importStatement()
{
    // При ошибке загрузки запрещено перезаписывать недоступную базу пустым снимком.
    if (!state_) return;
    const auto selectedFile = QFileDialog::getOpenFileName(this, "Выберите выписку", {},
        "CSV-файлы (*.csv);;Все файлы (*)");
    if (selectedFile.isEmpty()) return; // Отмена ничего не меняет.
#ifdef _WIN32
    const std::filesystem::path path(selectedFile.toStdWString());
#else
    const auto path = std::filesystem::u8path(selectedFile.toStdString());
#endif
    application::StatementImportOutcome result;
    try
    {
        const auto database = infrastructure::defaultDatabasePath();
        std::filesystem::create_directories(database.parent_path());
        infrastructure::SqliteStorage storage(database);
        result = application::StatementImportService().importFile(*state_, path, storage); // Сервис читает CSV, проверяет строки, обрабатывает совпадения и сохраняет результат.
    }
    catch (const std::exception& e)
    {
        QMessageBox message(QMessageBox::Warning, "Не удалось импортировать выписку",
            "Выписка не добавлена. Прежние данные сохранены. Проверьте файл и попробуйте ещё раз.",
            QMessageBox::Ok, this);
        message.setDetailedText(QString::fromUtf8(e.what()));
        message.exec();
        return;
    }

    importErrors_ = std::move(result.errors); // Ошибки последнего импорта остаются в памяти окна для показа по кнопке.
    importErrorsButton_->setText(QString("Ошибки выписки (%1)")
        .arg(static_cast<qulonglong>(importErrors_.size())));
    importErrorsButton_->setVisible(!importErrors_.empty());
    if (result.saved)
    {
        refreshViews();
        if (result.latestAddedPeriod)
        {
            const ViewFilter filter{result.latestAddedPeriod->first, result.latestAddedPeriod->second, std::nullopt};
            overview_->setFilter(filter);
            transactionsPage_->setFilter(filter);
            budgetsPage_->setPeriod(filter.year, filter.month);
            unusualPage_->setFilter(filter);
        }
    }
    navigation_->setCurrentRow(0);
    updateDuplicateStatus();
    QString summary;
    if (result.alreadyImported)
        summary = "Эта выписка уже добавлена. Открыты сохранённые данные.";
    else if (!result.saved && !importErrors_.empty())
        summary = "Не удалось добавить операции из выписки.";
    else if (!result.saved)
        summary = "В выписке нет операций.";
    else
        summary = QString("Добавлено операций: %1.").arg(static_cast<qulonglong>(result.added));
    if (result.pending)
        summary += QString(" Возможных повторов: %1.").arg(static_cast<qulonglong>(result.pending));
    if (!importErrors_.empty())
        summary += QString(" Ошибок строк: %1 — см. «Ошибки выписки».")
            .arg(static_cast<qulonglong>(importErrors_.size()));
    statusBar()->showMessage(summary);
}

void MainWindow::showImportErrors()
{
    if (importErrors_.empty()) return;
    ImportErrorsDialog dialog(importErrors_, this); // Создаёт окно со списком номеров строк и причин ошибок импорта.
    dialog.exec();
}

void MainWindow::saveBudget(const domain::Budget* existing)
{
    if (!state_) return;
    try
    {
        BudgetDialog dialog(*state_, budgetsPage_->year(), budgetsPage_->month(), existing, this);
        if (dialog.exec() != QDialog::Accepted || !dialog.budget()) return;
        const auto database = infrastructure::defaultDatabasePath();
        std::filesystem::create_directories(database.parent_path());
        infrastructure::SqliteStorage storage(database);
        application::BudgetEditor::setBudget(*state_, *dialog.budget(), storage);
    }
    catch (const std::exception& e)
    {
        QMessageBox message(QMessageBox::Warning, "Не удалось сохранить бюджет",
            "Бюджет не сохранён. Прежние данные оставлены без изменений.", QMessageBox::Ok, this);
        message.setDetailedText(QString::fromUtf8(e.what()));
        message.exec();
        return;
    }
    refreshViews();
    statusBar()->showMessage("Бюджет сохранён.");
}

void MainWindow::removeBudget(qulonglong sourceIndex)
{
    if (!state_ || sourceIndex >= state_->budgets.size()) return;
    const auto index = static_cast<std::size_t>(sourceIndex);
    const auto& budget = state_->budgets[index];
    QMessageBox confirm(QMessageBox::Question, "Удалить бюджет?",
        "Удалить лимит категории «" + QString::fromStdString(budget.category().name())
        + "» за " + QString::fromStdString(domain::Date(budget.year(), budget.month(), 1).toIsoString().substr(0,7))
        + "?\nОперации останутся без изменений.", QMessageBox::NoButton, this);
    confirm.setTextFormat(Qt::PlainText);
    auto* remove = confirm.addButton("Удалить", QMessageBox::AcceptRole);
    auto* cancel = confirm.addButton("Отмена", QMessageBox::RejectRole);
    confirm.setDefaultButton(cancel);
    confirm.exec();
    if (confirm.clickedButton() != remove) return;
    try
    {
        infrastructure::SqliteStorage storage(infrastructure::defaultDatabasePath());
        application::BudgetEditor::removeBudget(*state_, index, storage);
    }
    catch (const std::exception& e)
    {
        QMessageBox message(QMessageBox::Warning, "Не удалось удалить бюджет",
            "Бюджет не удалён. Прежние данные оставлены без изменений.", QMessageBox::Ok, this);
        message.setDetailedText(QString::fromUtf8(e.what()));
        message.exec();
        return;
    }
    refreshViews();
    statusBar()->showMessage("Бюджет удалён.");
}
}
