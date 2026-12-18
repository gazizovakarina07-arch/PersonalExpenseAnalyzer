#include "personal_expense/application/StatementImportService.h"
#include "personal_expense/application/OperationEditor.h"
#include "personal_expense/application/BudgetEditor.h"
#include "personal_expense/application/BudgetCalculator.h"
#include "personal_expense/application/ReportGenerator.h"
#include "personal_expense/application/UnusualExpenseDetector.h"
#include "personal_expense/infrastructure/SqliteStorage.h"
#include "personal_expense/infrastructure/CsvStatementExporter.h"
#include "personal_expense/infrastructure/StatementImporter.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace personal_expense;
namespace fs = std::filesystem;
namespace
{
void require(bool ok, const char* message)
{ if (!ok) throw std::runtime_error(message); }

struct Fixture
{
    fs::path root;
    Fixture()
    {
        root = fs::temp_directory_path() / ("expense-workflow-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
        if (!fs::create_directory(root)) throw std::runtime_error("test directory not created");
    }
    ~Fixture()
    {
        std::error_code error;
        for (fs::directory_iterator i(root, error), end; !error && i != end; i.increment(error))
            fs::remove(i->path(), error);
        fs::remove(root, error);
    }
    fs::path write(const fs::path& name, const std::string& contents)
    {
        const auto path = root / name;
        std::ofstream file(path, std::ios::binary);
        file << contents;
        if (!file) throw std::runtime_error("test CSV write failed");
        return path;
    }
};
}

int main()
{
    try
    {
        Fixture files;
        infrastructure::SqliteStorage storage(files.root / "profile.db");
        application::StatementImportService importer;
        application::AppState state;
        const std::string header = "date;description;amount;account\n";
        const auto original = files.write(fs::u8path("Выписка.csv"), header
            + "2026-10-01;Заработная плата;10000.00;Карта\n"
              "2026-10-02;Пятерочка;-500.00;Карта\n"
              "2026-10-03;ИП Соколов;-200.00;Карта\n"
              "2026-10-04;Магнит;-300.00;Наличные\n"
              "2026-11-01;Магнит;-100.00;Карта\n"
              "2026-11-02;Неизвестный;-25000.00;Карта\n");
        const auto first = importer.importFile(state, original, storage);
        require(first.saved && first.added == 6 && first.errors.empty(), "workflow import failed");
        require(state.transactions[1].category()->name() == "Продукты"
            && !state.transactions[2].hasCategory(), "initial categorization failed");

        application::OperationEditor::changeCategory(state, 1,
            domain::Category("Дом", domain::CategoryType::Expense), storage);
        const domain::Category taxi("Такси", domain::CategoryType::Expense);
        application::OperationEditor::createExactRule(state, 2, taxi, storage);
        application::BudgetEditor::setBudget(state, domain::Budget(taxi, 2026, 10, 15000), storage);

        // Имитируем перезапуск: читаем новый снимок с диска, а не продолжаем старый.
        auto restored = storage.load();
        require(restored.transactions.size() == 6 && restored.rules.size() == 1
            && restored.budgets.size() == 1 && restored.importedContents.size() == 1,
            "restart lost operations or settings");
        require(restored.transactions[1].category()->name() == "Дом"
            && restored.transactions[2].category()->name() == "Такси", "manual categories lost");
        const auto budget = application::BudgetCalculator().calculate(restored.budgets[0], restored.transactions);
        require(budget.spentCents == 20000 && budget.exceededCents == 5000
            && budget.status == application::BudgetStatus::Exceeded, "restored budget incorrect");

        const auto repeated = importer.importFile(restored, original, storage);
        require(repeated.alreadyImported && !repeated.saved && restored.transactions.size() == 6
            && restored.transactions[1].category()->name() == "Дом", "repeat lost manual correction");

        const auto overlap = files.write("overlap.csv", header
            + "2026-10-02;Пятерочка;-500.00;Карта\n"
              "2026-11-05;ИП Соколов;-350.00;Карта\n");
        const auto added = importer.importFile(restored, overlap, storage);
        require(added.added == 1 && added.pending == 0 && added.matched == 1 && restored.pending.empty()
            && restored.transactions.back().category()->name() == "Такси", "rule reuse or overlap failed");
        restored = storage.load();
        require(restored.transactions.size() == 7 && restored.pending.empty()
            && restored.importedContents.size() == 2, "second restart lost import state");

        const auto report = application::ReportGenerator().generate(restored.transactions, 2026, 10);
        require(report.transactionCount == 4 && report.income == 1000000
            && report.expenses == 100000 && report.difference == 900000
            && report.expenseCategories.named.at("Дом") == 50000
            && report.expenseCategories.named.at("Такси") == 20000, "monthly report incorrect");
        const auto unusual = application::UnusualExpenseDetector().analyze(restored.transactions, 2026, 11);
        require(unusual.expenses.size() == 1 && unusual.expenses[0].aboveThreshold
            && restored.transactions[unusual.expenses[0].transactionIndex].description() == "Неизвестный",
            "unusual expense lost after restart");

        const auto exported = files.root / fs::u8path("Копия октября.csv");
        require(infrastructure::CsvStatementExporter().exportMonth(exported, restored.transactions, 2026, 10) == 4,
            "workflow export count incorrect");
        const auto checked = infrastructure::StatementImporter().importFile(exported);
        require(checked.categoriesProvided && checked.errors.empty() && checked.transactions.size() == 4,
            "export cannot be read back");
        for (std::size_t i = 0; i < checked.transactions.size(); ++i)
        {
            const auto& before = restored.transactions[i];
            const auto& after = checked.transactions[i];
            require(before.date().toIsoString() == after.date().toIsoString()
                && before.description() == after.description() && before.amountCents() == after.amountCents()
                && before.account().name() == after.account().name()
                && before.hasCategory() == after.hasCategory(), "export changed operation");
            if (before.hasCategory()) require(before.category()->name() == after.category()->name(),
                "export changed category");
        }
        application::AppState copied;
        infrastructure::SqliteStorage copyStorage(files.root / "copy.db");
        importer.importFile(copied, exported, copyStorage);
        const auto copiedReport = application::ReportGenerator().generate(copyStorage.load().transactions, 2026, 10);
        require(copiedReport.income == report.income && copiedReport.expenses == report.expenses
            && copied.transactions[1].category()->name() == "Дом", "new profile lost exported categories");
        require(storage.load().pending.empty() && storage.load().transactions.size() == 7,
            "export changed original database");
        std::cout << "PASSED: import, edit, rules, budgets, restart, report and export\n";
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
