#include "personal_expense/gui/OverviewPage.h"
#include "personal_expense/gui/MainWindow.h"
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
#include "personal_expense/application/StatementMerger.h"
#include "personal_expense/infrastructure/SqliteStorage.h"
#include "personal_expense/infrastructure/StatementImporter.h"
#include <QFile>
#include <QCheckBox>
#include <QBrush>
#include <QFileInfo>
#include <QApplication>
#include <QComboBox>
#include <QSettings>
#include <QListWidget>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QTemporaryDir>
#include <QTableWidget>
#include <QTableView>
#include <iostream>
#include <stdexcept>
#include <filesystem>
#include <limits>

using namespace personal_expense;
void require(bool ok, const char* message)
{ if (!ok) throw std::runtime_error(message); }

class FailingStorage : public application::Storage
{
public:
    void save(const application::AppState&) override { throw std::runtime_error("test write failure"); }
    application::AppState load() const override { return {}; }
};

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    try
    {
        // Настройки теста изолированы от настоящего приложения.
        QTemporaryDir temporary;
        require(temporary.isValid(), "temporary settings directory failed");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temporary.path());
        QCoreApplication::setOrganizationName("PersonalExpenseAnalyzerTests");
        QCoreApplication::setApplicationName("GuiTableTests");
        QSettings settings;
        settings.setValue("overview/year", 2026);
        settings.setValue("overview/month", 11);
        const auto expense = domain::Category("Продукты", domain::CategoryType::Expense);
        std::vector<domain::Transaction> rows{
            {domain::Date(2026,11,1), "Покупка", -90000, domain::Account("Карта"), expense},
            {domain::Date(2026,11,2), "Зарплата", 1000000, domain::Account("Карта")},
            {domain::Date(2026,11,3), "Ларёк", -10000, domain::Account("Наличные")},
            {domain::Date(2026,10,1), "Прошлый месяц", -50000, domain::Account("Карта"), expense},
            {domain::Date(2026,11,4), "Возврат", 20000, domain::Account("Все счета")}
        };
        // Проверяем настоящий CSV из диалога обратным чтением, не трогая рабочую базу.
        rows[0].assignCategory(domain::Category("Покупки; дом", domain::CategoryType::Expense));
        gui::ExportDialog monthExport(rows, {2026,11,std::nullopt});
        require(monthExport.findChild<QLabel*>("exportSummary")->text().contains("Операций: 4"),
            "export preview includes wrong month");
        auto* exportPath = monthExport.findChild<QLineEdit*>("exportPath");
        require(exportPath->isReadOnly(), "export requires typing a path");
        const auto csvPath = temporary.filePath("Выписка ноября.csv");
        exportPath->setText(csvPath);
        monthExport.accept();
        require(monthExport.result() == QDialog::Accepted && monthExport.exportedCount() == 4,
            "export did not complete");
#ifdef _WIN32
        const auto csvFile = std::filesystem::path(csvPath.toStdWString());
#else
        const auto csvFile = std::filesystem::u8path(csvPath.toUtf8().toStdString());
#endif
        const auto reimported = infrastructure::StatementImporter().importFile(csvFile);
        require(reimported.errors.empty() && reimported.transactions.size() == 4,
            "GUI CSV cannot be imported again");
        require(reimported.transactions[0].category()->name() == "Покупки; дом"
            && !reimported.transactions[2].hasCategory()
            && reimported.transactions[1].amountCents() == 1000000,
            "GUI export changed categories, missing category or income amount");
        QFile savedFile(csvPath);
        require(savedFile.open(QIODevice::ReadOnly), "cannot inspect CSV");
        const auto originalCsv = savedFile.readAll();
        savedFile.close();
        require(originalCsv.startsWith("\xEF\xBB\xBF") && originalCsv.contains("Без категории"),
            "CSV lost UTF-8 BOM or unknown category label");
        gui::ExportDialog existingExport(rows, {2026,11,std::nullopt});
        existingExport.findChild<QLineEdit*>("exportPath")->setText(csvPath);
        existingExport.accept();
        require(existingExport.result() != QDialog::Accepted
            && existingExport.findChild<QLabel*>("exportError")->text().contains("уже существует"),
            "existing file accepted for overwrite");
        require(savedFile.open(QIODevice::ReadOnly) && savedFile.readAll() == originalCsv,
            "existing CSV was modified");
        savedFile.close();
        gui::ExportDialog accountExport(rows, {2026,11,std::string("Все счета")});
        require(accountExport.findChild<QLabel*>("exportSummary")->text().contains("Операций: 1"),
            "export confused actual account name with all accounts");
        accountExport.findChild<QLineEdit*>("exportPath")->setText(temporary.filePath("account.csv"));
        accountExport.accept();
        require(accountExport.result() == QDialog::Accepted && accountExport.exportedCount() == 1,
            "export ignored account filter");
        const auto accountCsv = infrastructure::StatementImporter().importFile(csvFile.parent_path() / "account.csv");
        require(accountCsv.errors.empty() && accountCsv.transactions.size() == 1
            && accountCsv.transactions[0].account().name() == "Все счета"
            && accountCsv.transactions[0].description() == "Возврат",
            "export wrote operations from another account");
        gui::ExportDialog cancelledExport(rows, {2026,11,std::nullopt});
        const auto cancelledPath = temporary.filePath("cancelled.csv");
        cancelledExport.findChild<QLineEdit*>("exportPath")->setText(cancelledPath);
        cancelledExport.reject();
        require(!QFileInfo::exists(cancelledPath), "cancelling export created a file");
        gui::ExportDialog emptyExport(rows, {2026,12,std::nullopt});
        emptyExport.findChild<QLineEdit*>("exportPath")->setText(temporary.filePath("empty.csv"));
        emptyExport.accept();
        require(emptyExport.result() != QDialog::Accepted
            && !QFileInfo::exists(temporary.filePath("empty.csv")), "empty GUI export created a file");
        gui::ExportDialog failedExport(rows, {2026,11,std::string("Карта")});
        failedExport.findChild<QLineEdit*>("exportPath")->setText(temporary.filePath("missing/fail.csv"));
        failedExport.accept();
        require(failedExport.result() != QDialog::Accepted
            && !failedExport.findChild<QLabel*>("exportError")->text().isEmpty(),
            "export error closed dialog or lost error message");
        failedExport.findChild<QLineEdit*>("exportPath")->setText(temporary.filePath("retry.csv"));
        failedExport.accept();
        require(failedExport.result() == QDialog::Accepted && failedExport.exportedCount() == 2,
            "export cannot recover after write failure");
        require(rows.size() == 5 && rows[0].category()->name() == "Покупки; дом"
            && !rows[2].hasCategory(), "export modified source operations");
        rows[0].assignCategory(expense);

        gui::TransactionsTableModel model;
        model.setTransactions(&rows);
        model.setFilter({2026,11,std::nullopt}, gui::OperationKind::All);
        require(model.rowCount() == 4 && model.columnCount() == 6, "month filter or status column failed");
        require(model.totals().income == 1020000 && model.totals().expenses == 100000,
            "table totals do not match filtered rows");
        require(!model.flags(model.index(0,0)).testFlag(Qt::ItemIsEditable), "read-only table became editable");
        require(model.data(model.index(2,gui::TransactionsTableModel::Category)).toString() == "Без категории",
            "unknown category lost");
        QSortFilterProxyModel proxy;
        proxy.setSourceModel(&model);
        proxy.setSortRole(gui::TransactionsTableModel::SortRole);
        proxy.sort(gui::TransactionsTableModel::Amount, Qt::AscendingOrder);
        require(proxy.index(0,gui::TransactionsTableModel::Amount).data(gui::TransactionsTableModel::SortRole).toLongLong() == -90000,
            "amount sorted as text");
        require(proxy.index(3,0).data(gui::TransactionsTableModel::TransactionIndexRole).toULongLong() == 1,
            "source operation identity lost after sorting");
        model.setFilter({2026,11,std::string("Карта")}, gui::OperationKind::Income);
        require(model.rowCount() == 1, "income/account filter failed");
        model.setFilter({2026,11,std::nullopt}, gui::OperationKind::Expense);
        require(model.rowCount() == 2, "expense filter failed");
        model.setFilter({2026,12,std::nullopt}, gui::OperationKind::All);
        require(model.rowCount() == 0, "empty month failed");
        model.setFilter({2026,11,std::string("Все счета")}, gui::OperationKind::All);
        require(model.rowCount() == 1, "real account confused with all-accounts option");
        model.setTransactions(nullptr);
        require(model.rowCount() == 0, "stale rows retained on unload");
        require(model.totals().income == 0 && model.totals().expenses == 0, "stale totals retained on unload");

        const auto taxiExpense = domain::Category("Такси", domain::CategoryType::Expense);
        std::vector<domain::Transaction> categoryRows{
            {domain::Date(2026,11,1), "Поездка 1", -10000, domain::Account("Карта"), taxiExpense},
            {domain::Date(2026,11,2), "Поездка 2", -20000, domain::Account("Наличные"), taxiExpense},
            {domain::Date(2026,11,3), "Возврат", 5000, domain::Account("Карта"), domain::Category("Такси", domain::CategoryType::Income)},
            {domain::Date(2026,11,4), "Неизвестная", -3000, domain::Account("Карта")},
            {domain::Date(2026,11,5), "Именованная", -5000, domain::Account("Карта"), domain::Category("Без категории", domain::CategoryType::Expense)},
            {domain::Date(2026,10,1), "Другая дата", -99900, domain::Account("Карта"), taxiExpense}
        };
        gui::TransactionsTableModel categoriesModel;
        categoriesModel.setTransactions(&categoryRows);
        const gui::CategoryFilter taxiFilter{gui::CategorySelection::Named, "Такси"};
        categoriesModel.setFilter({2026,11,std::nullopt}, gui::OperationKind::All, taxiFilter);
        require(categoriesModel.rowCount() == 3 && categoriesModel.totals().expenses == 30000
            && categoriesModel.totals().income == 5000, "category totals mixed income/expense or dates");
        categoriesModel.setFilter({2026,11,std::string("Карта")}, gui::OperationKind::Expense, taxiFilter);
        require(categoriesModel.rowCount() == 1 && categoriesModel.totals().expenses == 10000
            && categoriesModel.totals().income == 0, "combined category/account/kind filter failed");
        categoriesModel.setFilter({2026,11,std::nullopt}, gui::OperationKind::All,
            {gui::CategorySelection::Uncategorized, {}});
        require(categoriesModel.rowCount() == 1 && categoriesModel.totals().expenses == 3000, "unknown category filter failed");
        categoriesModel.setFilter({2026,11,std::nullopt}, gui::OperationKind::All,
            {gui::CategorySelection::Named, "Без категории"});
        require(categoriesModel.rowCount() == 1 && categoriesModel.totals().expenses == 5000,
            "literal category confused with absent category");
        categoriesModel.setFilter({2026,12,std::nullopt}, gui::OperationKind::All, taxiFilter);
        require(categoriesModel.rowCount() == 0 && categoriesModel.totals().expenses == 0, "empty category totals not cleared");
        const auto maximum = std::numeric_limits<std::int64_t>::max();
        const auto minimum = std::numeric_limits<std::int64_t>::min();
        std::vector<domain::Transaction> extremeRows{
            {domain::Date(2026,11,1), "Большой доход", maximum, domain::Account("Карта")},
            {domain::Date(2026,11,1), "Ещё доход", 1, domain::Account("Карта")},
            {domain::Date(2026,11,1), "Большой расход", minimum, domain::Account("Карта")}
        };
        categoriesModel.setTransactions(&extremeRows);
        categoriesModel.setFilter({2026,11,std::nullopt}, gui::OperationKind::All);
        require(categoriesModel.rowCount() == 3 && categoriesModel.totals().incomeOverflow
            && categoriesModel.totals().expenseOverflow, "overflow corrupted totals or hid rows");

        gui::OverviewPage overview;
        gui::TransactionsPage page;
        QObject::connect(&overview, &gui::OverviewPage::filterChanged, &page, [&] { page.setFilter(overview.filter()); });
        QObject::connect(&page, &gui::TransactionsPage::filterChanged, &overview, [&] { overview.setFilter(page.filter()); });
        page.setTransactions(&rows);
        overview.setTransactions(&rows);
        require(page.filter().month == 11, "initial month not synchronized");
        auto* tableCategory = page.findChild<QComboBox*>("transactionsCategory");
        auto* tableKind = page.findChild<QComboBox*>("transactionsKind");
        auto* tableTotals = page.findChild<QLabel*>("transactionsTotals");
        require(tableCategory && tableKind && tableTotals, "category/total controls missing");
        tableCategory->setCurrentIndex(tableCategory->findData(QString("Продукты"), Qt::UserRole + 1));
        require(tableTotals->text().contains("900,00 ₽") && tableTotals->text().contains("фильтрам: 1"),
            "GUI category total wrong");
        tableKind->setCurrentIndex(1);
        require(tableTotals->text().contains("фильтрам: 0"), "GUI category/kind filter failed");
        tableKind->setCurrentIndex(0);
        tableCategory->setCurrentIndex(0);
        std::vector<domain::Transaction> recategorized{rows[0]};
        gui::TransactionsPage categoryPage;
        categoryPage.setTransactions(&recategorized);
        categoryPage.setFilter({2026,11,std::nullopt});
        auto* stickyCategory = categoryPage.findChild<QComboBox*>("transactionsCategory");
        stickyCategory->setCurrentIndex(stickyCategory->findData(QString("Продукты"), Qt::UserRole + 1));
        recategorized[0].clearCategory();
        categoryPage.setTransactions(&recategorized);
        require(stickyCategory->currentData(Qt::UserRole + 1).toString() == "Продукты"
            && categoryPage.findChild<QLabel*>("transactionsTotals")->text().contains("фильтрам: 0"),
            "last category edit unexpectedly reset the category filter");
        auto* tableMonth = page.findChild<QComboBox*>("transactionsMonth");
        auto* overviewAccount = overview.findChild<QComboBox*>("overviewAccount");
        require(tableMonth && overviewAccount, "filter controls missing");
        tableMonth->setCurrentIndex(9);
        require(overview.filter().month == 10, "table-to-overview sync failed");
        overviewAccount->setCurrentIndex(overviewAccount->findData(QString("Карта")));
        require(page.filter().account == std::optional<std::string>("Карта"), "overview-to-table sync failed");
        require(settings.value("overview/month").toInt() == 10, "table month was not remembered");

        // Запись тестируется только во временной базе, никогда в рабочей базе пользователя.
        const auto database = std::filesystem::u8path(temporary.path().toStdString()) / "editor.db";
        infrastructure::SqliteStorage storage(database);
        application::AppState state;
        state.transactions = rows;
        state.importedContents.push_back("original CSV contents");
        state.budgets.emplace_back(expense, 2026, 11, 100000);
        state.pending.push_back({rows[0], "pending.csv"});
        storage.save(state);
        const auto taxi = domain::Category("Такси", domain::CategoryType::Expense);
        application::OperationEditor::changeCategory(state, 2, taxi, storage);
        require(storage.load().transactions[2].category()->name() == "Такси", "category not persisted");
        require(!state.transactions[1].hasCategory(), "another operation changed");
        application::OperationEditor::changeCategory(state, 2, std::nullopt, storage);
        require(!storage.load().transactions[2].hasCategory(), "clear category not persisted");

        gui::CategoryDialog categoryDialog("Ларёк", domain::CategoryType::Expense, state,
            std::nullopt, gui::CategoryDialogMode::CreateRule);
        auto* choice = categoryDialog.findChild<QComboBox*>("categoryChoice");
        require(choice && categoryDialog.findChildren<QComboBox*>().size() == 1, "unexpected condition selector");
        choice->setEditText("Такси");
        require(QMetaObject::invokeMethod(&categoryDialog, "accept", Qt::DirectConnection), "accept unavailable");
        require(categoryDialog.selectedCategory() && categoryDialog.selectedCategory()->name() == "Такси", "category dialog failed");

        application::OperationEditor::createExactRule(state, 2, taxi, storage);
        auto saved = storage.load();
        require(saved.rules.size() == 1 && saved.rules[0].kind == application::RuleKind::ExactDescription
            && saved.rules[0].text == "Ларёк" && saved.transactions[2].category()->name() == "Такси", "rule and operation not saved together");
        require(saved.importedContents == state.importedContents && saved.pending.size() == 1 && saved.budgets.size() == 1,
            "other state lost during edit");
        application::ImportResult imported;
        imported.transactions.emplace_back(domain::Date(2026,12,1), "ЛАРЕК", -5000, domain::Account("Карта"));
        const auto merged = application::mergeStatement(saved, imported, "new file", "future.csv");
        require(merged.state.transactions.back().category()->name() == "Такси", "saved exact rule not reused");
        application::OperationEditor::createExactRule(state, 2, expense, storage);
        require(state.rules.size() == 1 && state.rules[0].category.name() == "Продукты", "duplicate exact rule retained");
        application::OperationEditor::changeRuleCategory(state, 0, taxi, storage);
        require(storage.load().rules[0].category.name() == "Такси"
            && state.transactions[2].category()->name() == "Продукты", "rule edit recategorized old operations");
        gui::RulesDialog rulesDialog(state, [](auto, auto) {}, [](auto) {});
        require(rulesDialog.findChild<QListWidget*>("userRulesList")->count() == 1, "saved rule missing from manager");

        FailingStorage failing;
        bool rejected = false;
        try { application::OperationEditor::createExactRule(state, 2, taxi, failing); }
        catch (const std::runtime_error&) { rejected = true; }
        require(rejected && state.transactions[2].category()->name() == "Продукты"
            && state.rules.size() == 1, "write failure changed in-memory operation/rules");
        rejected = false;
        try { application::OperationEditor::changeCategory(state, 2, domain::Category("Зарплата", domain::CategoryType::Income), storage); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "expense accepted income category");
        application::OperationEditor::removeRule(state, 0, storage);
        require(storage.load().rules.empty() && state.transactions[2].category()->name() == "Продукты", "rule deletion changed old category");
        gui::ImportErrorsDialog errorsDialog({{3, "Неверная дата"}, {8, "Неверная сумма"}});
        auto* errorsTable = errorsDialog.findChild<QTableWidget*>("importErrorsTable");
        require(errorsTable && errorsTable->rowCount() == 2
            && errorsTable->item(0,0)->text() == "3" && errorsTable->item(1,1)->text() == "Неверная сумма",
            "import errors missing or wrong line numbers");

        require(application::BudgetEditor::parseLimit("1000") == 100000
            && application::BudgetEditor::parseLimit("1000,50") == 100050
            && application::BudgetEditor::parseLimit("1000.5") == 100050, "budget limit parsing failed");
        for (const auto* invalid : {"", "0", "-1", ".50", "1,", "1,234", "1 000", "abc", "92233720368547758.08"})
        {
            bool failed = false;
            try { application::BudgetEditor::parseLimit(invalid); }
            catch (const std::invalid_argument&) { failed = true; }
            require(failed, "invalid budget limit accepted");
        }
        application::AppState budgetState;
        budgetState.transactions = {
            {domain::Date(2026,11,1), "Поездка", -30000, domain::Account("Карта"), taxi},
            {domain::Date(2026,11,2), "Поездка", -20000, domain::Account("Наличные"), taxi},
            {domain::Date(2026,11,3), "Возврат", 5000, domain::Account("Карта"), domain::Category("Такси", domain::CategoryType::Income)},
            {domain::Date(2026,10,1), "Прошлый месяц", -999900, domain::Account("Карта"), taxi}
        };
        budgetState.importedContents.push_back("budget CSV");
        budgetState.pending.push_back({budgetState.transactions[0], "overlap.csv"});
        budgetState.rules.push_back({application::RuleKind::ExactDescription, "Поездка", taxi});
        infrastructure::SqliteStorage budgetStorage(std::filesystem::u8path(temporary.path().toStdString()) / "budgets.db");
        application::BudgetEditor::setBudget(budgetState, domain::Budget(taxi, 2026, 12, 200000), budgetStorage);
        application::BudgetEditor::setBudget(budgetState, domain::Budget(taxi, 2026, 11, 100000), budgetStorage);
        require(budgetStorage.load().budgets.size() == 2, "budget not persisted");

        gui::BudgetsPage budgetPage;
        budgetPage.setState(&budgetState);
        budgetPage.setPeriod(2026,11);
        auto* budgetTable = budgetPage.findChild<QTableWidget*>("budgetsTable");
        require(budgetTable && budgetTable->rowCount() == 1 && budgetTable->item(0,2)->text() == "500,00 ₽"
            && budgetTable->item(0,3)->text() == "Осталось: 500,00 ₽", "budget calculation or period filter failed");
        qulonglong selectedBudget = 999;
        QObject::connect(&budgetPage, &gui::BudgetsPage::editRequested, &budgetPage, [&](qulonglong i) { selectedBudget = i; });
        budgetTable->selectRow(0);
        budgetPage.findChild<QPushButton*>("editBudgetButton")->click();
        require(selectedBudget == 1, "visible budget row confused with state index");

        application::BudgetEditor::setBudget(budgetState, domain::Budget(taxi, 2026, 11, 40000), budgetStorage);
        budgetPage.setState(&budgetState);
        require(budgetState.budgets.size() == 2 && budgetTable->item(0,3)->text() == "Превышение: 100,00 ₽", "budget update duplicated or excess wrong");
        application::BudgetEditor::setBudget(budgetState, domain::Budget(taxi, 2026, 11, 50000), budgetStorage);
        budgetPage.setState(&budgetState);
        require(budgetTable->item(0,3)->text() == "Лимит исчерпан", "exhausted budget status wrong");

        gui::BudgetDialog newBudget(budgetState, 2027, 1);
        newBudget.findChild<QComboBox*>("budgetCategory")->setEditText("Такси");
        newBudget.findChild<QLineEdit*>("budgetLimit")->setText("1000,50");
        QMetaObject::invokeMethod(&newBudget, "accept", Qt::DirectConnection);
        require(newBudget.budget() && newBudget.budget()->limitCents() == 100050
            && newBudget.budget()->month() == 1 && newBudget.budget()->year() == 2027, "budget dialog parsing failed");
        gui::BudgetDialog duplicateBudget(budgetState, 2026, 11);
        duplicateBudget.findChild<QComboBox*>("budgetCategory")->setEditText("Такси");
        duplicateBudget.findChild<QLineEdit*>("budgetLimit")->setText("1000");
        QMetaObject::invokeMethod(&duplicateBudget, "accept", Qt::DirectConnection);
        require(!duplicateBudget.budget() && !duplicateBudget.findChild<QLabel*>("budgetDialogError")->text().isEmpty(),
            "duplicate budget dialog silently overwrote a budget");
        gui::BudgetDialog editBudget(budgetState, 2026, 11, &budgetState.budgets[1]);
        editBudget.findChild<QLineEdit*>("budgetLimit")->setText("600");
        QMetaObject::invokeMethod(&editBudget, "accept", Qt::DirectConnection);
        require(editBudget.budget() && editBudget.budget()->limitCents() == 60000, "budget edit dialog failed");

        rejected = false;
        try { application::BudgetEditor::setBudget(budgetState, domain::Budget(taxi, 2026, 11, 1), failing); }
        catch (const std::runtime_error&) { rejected = true; }
        require(rejected && budgetState.budgets[1].limitCents() == 50000
            && budgetStorage.load().budgets[1].limitCents() == 50000, "failed budget save changed memory/database");
        rejected = false;
        try { application::BudgetEditor::removeBudget(budgetState, 1, failing); }
        catch (const std::runtime_error&) { rejected = true; }
        require(rejected && budgetState.budgets.size() == 2, "failed budget removal lost data");
        application::BudgetEditor::removeBudget(budgetState, 1, budgetStorage);
        const auto afterBudgetRemoval = budgetStorage.load();
        require(afterBudgetRemoval.budgets.size() == 1 && afterBudgetRemoval.transactions.size() == 4
            && afterBudgetRemoval.importedContents == budgetState.importedContents
            && afterBudgetRemoval.rules.size() == 1 && afterBudgetRemoval.pending.size() == 1,
            "budget deletion lost unrelated state");
        budgetPage.setState(&budgetState);
        require(budgetTable->rowCount() == 0, "removed budget still displayed");
        QObject::connect(&budgetPage, &gui::BudgetsPage::periodChanged, &page, [&] {
            auto selected = page.filter();
            selected.year = budgetPage.year();
            selected.month = budgetPage.month();
            page.setFilter(selected);
            overview.setFilter(selected);
        });
        budgetPage.findChild<QComboBox*>("budgetsMonth")->setCurrentIndex(11);
        require(page.filter().month == 12 && overview.filter().month == 12 && budgetTable->rowCount() == 1,
            "budget period did not synchronize");
        budgetPage.setState(nullptr);
        require(!budgetPage.isEnabled() && budgetTable->rowCount() == 0, "stale budgets visible after unload");

        std::vector<domain::Transaction> unusualRows;
        for (int i = 0; i < 5; ++i)
            unusualRows.emplace_back(domain::Date(2026,11,i+1), "Обычная поездка", -10000,
                domain::Account(i < 3 ? "Карта" : "Наличные"), taxi);
        unusualRows.emplace_back(domain::Date(2026,11,6), "Дорогая поездка", -150000, domain::Account("Карта"), taxi);
        unusualRows.emplace_back(domain::Date(2026,11,7), "Крупная покупка", -2000001, domain::Account("Карта"));
        unusualRows.emplace_back(domain::Date(2026,11,8), "Ровно порог", -2000000, domain::Account("Карта"));
        for (int i = 0; i < 5; ++i)
            unusualRows.emplace_back(domain::Date(2026,11,i+1), "Обычная покупка", -50000, domain::Account("Наличные"), expense);
        unusualRows.emplace_back(domain::Date(2026,11,9), "Две причины", -3000000, domain::Account("Наличные"), expense);
        unusualRows.emplace_back(domain::Date(2026,11,10), "Большой доход", 9000000, domain::Account("Карта"));
        unusualRows.emplace_back(domain::Date(2026,12,1), "Другой месяц", -9000000, domain::Account("Карта"));
        gui::UnusualExpensesPage unusualPage;
        unusualPage.setTransactions(&unusualRows);
        unusualPage.setFilter({2026,11,std::nullopt});
        auto* unusualTable = unusualPage.findChild<QTableView*>("unusualTable");
        auto* unusualStatus = unusualPage.findChild<QLabel*>("unusualStatus");
        require(unusualTable && unusualStatus && unusualTable->model()->rowCount() == 3,
            "unusual page threshold/median/month filter failed");
        bool haveThreshold = false, haveMedian = false, haveBoth = false;
        for (int row = 0; row < unusualTable->model()->rowCount(); ++row)
        {
            const auto description = unusualTable->model()->index(row,1).data().toString();
            const auto reason = unusualTable->model()->index(row,5).data().toString();
            if (description == "Крупная покупка") haveThreshold = reason.contains("20 000,00 ₽");
            if (description == "Дорогая поездка") haveMedian = reason.contains("медианы") && !reason.contains("Сумма больше");
            if (description == "Две причины") haveBoth = reason.contains("Сумма больше") && reason.contains("медианы");
        }
        require(haveThreshold && haveMedian && haveBoth, "unusual reasons missing");
        unusualTable->setCurrentIndex(unusualTable->model()->index(0,0));
        require(!unusualPage.findChild<QLabel*>("unusualDetails")->text().isEmpty(), "selected reason not displayed");
        unusualTable->sortByColumn(2, Qt::DescendingOrder);
        require(unusualTable->model()->index(0,1).data().toString() == "Две причины", "unusual amount sorted as text");
        unusualPage.setFilter({2026,11,std::string("Карта")});
        require(unusualTable->model()->rowCount() == 1 && unusualStatus->text().contains("недостаточно"),
            "account filter used other-account median history");
        unusualPage.setFilter({2027,1,std::nullopt});
        require(unusualTable->model()->rowCount() == 0 && unusualStatus->text().contains("не найдено"), "empty unusual month retained rows");
        unusualPage.setFilter({2026,11,std::nullopt});
        unusualRows[5].clearCategory();
        unusualPage.setTransactions(&unusualRows);
        require(unusualTable->model()->rowCount() == 2, "unusual result not recalculated after category change");
        QObject::connect(&unusualPage, &gui::UnusualExpensesPage::filterChanged, &page, [&] {
            page.setFilter(unusualPage.filter());
            overview.setFilter(unusualPage.filter());
            budgetPage.setPeriod(unusualPage.filter().year, unusualPage.filter().month);
        });
        unusualPage.findChild<QComboBox*>("unusualMonth")->setCurrentIndex(11);
        require(page.filter().month == 12 && overview.filter().month == 12 && budgetPage.month() == 12,
            "unusual filter not synchronized");
        std::vector<domain::Transaction> extremeUnusual{
            {domain::Date(2026,11,1), "Минимум", std::numeric_limits<std::int64_t>::min(), domain::Account("Карта")}
        };
        unusualPage.setTransactions(&extremeUnusual);
        unusualPage.setFilter({2026,11,std::nullopt});
        require(unusualTable->model()->rowCount() == 1 && !unusualTable->model()->index(0,2).data().toString().startsWith('-'),
            "INT64_MIN unusual amount formatting failed");
        std::vector<domain::Transaction> halfCentRows;
        for (auto cents : {50000,50000,50000,50001,50001,50001})
            halfCentRows.emplace_back(domain::Date(2026,11,1), "Обычная", -cents, domain::Account("Карта"), taxi);
        halfCentRows.emplace_back(domain::Date(2026,11,1), "Необычная", -150002, domain::Account("Карта"), taxi);
        unusualPage.setTransactions(&halfCentRows);
        require(unusualTable->model()->rowCount() == 1 && unusualTable->model()->index(0,5).data().toString().contains("500,005 ₽"),
            "half-cent median rounded or displayed incorrectly");
        unusualPage.setTransactions(nullptr);
        require(!unusualPage.isEnabled() && unusualTable->model()->rowCount() == 0, "unload retained unusual rows");
        // Ожидающие записи видны, но не попадают в суммы; общая проверка игнорирует месяц/счёт.
        application::AppState reviewState;
        reviewState.transactions.push_back(rows[0]);
        reviewState.pending.push_back({rows[0], "first.csv"});
        auto december = domain::Transaction(domain::Date(2026,12,17), "Вторая покупка", -70000, domain::Account("Наличные"));
        reviewState.pending.push_back({december, "second.csv"});
        reviewState.transactions.emplace_back(domain::Date(2027,1,1), "Январская покупка", -80000, domain::Account("Карта"));
        reviewState.pending.push_back({reviewState.transactions.back(), "third.csv"});
        gui::TransactionsPage reviewPage;
        reviewPage.setTransactions(&reviewState.transactions, &reviewState.pending);
        reviewPage.setFilter({2026,11,std::string("Карта")});
        auto* reviewTable = reviewPage.findChild<QTableView*>("transactionsTable");
        require(reviewTable->model()->rowCount() == 2, "pending missing from regular table");
        int pendingRow = -1;
        for (int i = 0; i < reviewTable->model()->rowCount(); ++i)
            if (reviewTable->model()->index(i,0).data(gui::TransactionsTableModel::PendingRole).toBool()) pendingRow = i;
        require(pendingRow >= 0 && reviewTable->model()->index(pendingRow,0).data(Qt::BackgroundRole).value<QBrush>().color() == QColor("#fff0f0"),
            "possible duplicate not highlighted");
        require(reviewPage.findChild<QLabel*>("transactionsTotals")->text().contains("900,00"),
            "regular totals lost accepted amount");
        reviewPage.showDuplicateReview();
        require(reviewTable->model()->rowCount() == 3
            && !reviewPage.findChild<QComboBox*>("transactionsMonth")->isEnabled(), "review limited to selected month/account");
        auto* reviewProxy = qobject_cast<QSortFilterProxyModel*>(reviewTable->model());
        auto* reviewModel = static_cast<gui::TransactionsTableModel*>(reviewProxy->sourceModel());
        require(reviewModel->totals().expenses == 0, "pending counted in totals");
        const auto reviewDb = std::filesystem::u8path(temporary.path().toUtf8().toStdString()) / "review.db";
        infrastructure::SqliteStorage reviewStorage(reviewDb);
        bool kept = false;
        QObject::connect(&reviewPage, &gui::TransactionsPage::duplicatesActionRequested, &reviewPage,
            [&](QList<qulonglong> indices, bool keep) {
                std::vector<std::size_t> selected;
                for (auto index : indices) selected.push_back(static_cast<std::size_t>(index));
                application::OperationEditor::resolveDuplicates(reviewState, selected, keep, reviewStorage);
                kept = keep;
                reviewPage.setTransactions(&reviewState.transactions, &reviewState.pending);
            });
        reviewTable->sortByColumn(gui::TransactionsTableModel::Amount, Qt::DescendingOrder);
        reviewTable->selectRow(0); // -700, а не первый индекс исходного массива.
        reviewPage.findChild<QPushButton*>("keepDuplicate")->click();
        require(kept && reviewState.transactions.back().description() == "Вторая покупка"
            && reviewState.pending.size() == 2, "sorted review resolved wrong operation");
        reviewTable->selectAll();
        reviewPage.findChild<QPushButton*>("skipDuplicate")->click();
        require(!kept && reviewState.pending.empty() && reviewStorage.load().pending.empty(), "bulk skip not saved");
        reviewPage.findChild<QCheckBox*>("duplicatesOnly")->setChecked(false);
        require(reviewPage.filter().month == 11 && reviewPage.filter().account == std::make_optional(std::string("Карта")),
            "review destroyed normal filters");
        // Главное окно: навигация из счётчика, сохранение выбора и обновление всех страниц.
        // Изолируем путь профиля; настоящая база пользователя недоступна этому окну.
        struct TestProfile
        {
            static const char* variable()
            {
#ifdef _WIN32
                return "LOCALAPPDATA";
#else
                return "HOME";
#endif
            }
            QByteArray previous = qgetenv(variable());
            bool existed = qEnvironmentVariableIsSet(variable());
            explicit TestProfile(const QString& path) { qputenv(variable(), path.toUtf8()); }
            ~TestProfile() { if (existed) qputenv(variable(), previous); else qunsetenv(variable()); }
        } testProfile(temporary.path());
        auto profileFolder = std::filesystem::u8path(temporary.path().toUtf8().toStdString());
#ifndef _WIN32
        profileFolder /= "Library/Application Support";
#endif
        profileFolder /= "PersonalExpenseAnalyzer";
        std::filesystem::create_directories(profileFolder);
        infrastructure::SqliteStorage profileStorage(profileFolder / "personal_expenses.db");
        application::AppState windowState;
        windowState.transactions.push_back(rows[0]);
        windowState.transactions.push_back(december);
        windowState.pending.push_back({rows[0], "first.csv"});
        windowState.pending.push_back({december, "second.csv"});
        profileStorage.save(windowState);
        gui::MainWindow window;
        auto* windowStatus = window.findChild<QLabel*>("dataStatus");
        require(windowStatus->text().contains("2"), "main window did not load pending count");
        windowStatus->linkActivated("review");
        auto* windowPage = window.findChild<gui::TransactionsPage*>();
        auto* windowTable = windowPage->findChild<QTableView*>("transactionsTable");
        require(window.findChild<QListWidget*>("navigation")->currentRow() == 1
            && windowTable->model()->rowCount() == 2, "counter link did not open all-month review");
        window.resize(1250, 780);
        window.show(); app.processEvents();
        const auto screenshot = qEnvironmentVariable("EXPENSE_TEST_SCREENSHOT");
        if (!screenshot.isEmpty()) require(window.grab().save(screenshot), "screenshot capture failed");
        windowTable->sortByColumn(gui::TransactionsTableModel::Amount, Qt::DescendingOrder);
        windowTable->selectRow(0);
        windowPage->findChild<QPushButton*>("keepDuplicate")->click();
        require(profileStorage.load().transactions.size() == 3 && windowTable->model()->rowCount() == 1,
            "main window keep not persisted/refreshed");
        windowTable->selectAll();
        windowPage->findChild<QPushButton*>("skipDuplicate")->click();
        require(profileStorage.load().pending.empty() && windowTable->model()->rowCount() == 0
            && windowStatus->isHidden(), "main window bulk skip left stale count");
        window.close();
        std::cout << "PASSED: GUI filters, categories, rules, duplicate review and atomic editing\n";
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
