#pragma once
#include "personal_expense/application/TransactionCategorizer.h"
#include "personal_expense/application/AppState.h"
#include "personal_expense/application/IStatementImporter.h"
#include "personal_expense/presentation/BudgetMenu.h"
#include <istream>
#include <ostream>
#include <string>
#include <vector>
#include <filesystem>
#include <functional>

namespace personal_expense::presentation
{
// Один сеанс работы. Ссылку на операции получаем от main; CSV не изменяем.
class ConsoleMenu
{
public:
    // main передаёт конкретное сохранение; меню не содержит SQL и не зависит от WinSQLite.
    using SaveFunction = std::function<void(const std::filesystem::path&, const application::AppState&)>;
    using ExportFunction = std::function<std::size_t(const std::filesystem::path&,
        const std::vector<domain::Transaction>&, int, int)>;
    ConsoleMenu(std::vector<domain::Transaction>& transactions, int year, int month,
        SaveFunction save = {}, ExportFunction exporter = {});
    ConsoleMenu(application::AppState& loadedState, int year, int month,
        std::filesystem::path database, SaveFunction save, ExportFunction exporter = {});
    void applyInitialRules();
    // Перенос настроек из сохранения; операции старого сеанса не импортируются.
    void importUserRules(const std::vector<application::RuleDefinition>& rules);
    void importBudgets(const std::vector<domain::Budget>& budgets);
    // Обычный запуск: место хранения задаёт приложение, пользователь не вводит путь.
    void useAutomaticStorage(std::filesystem::path database, bool newImport);
    // false: ввод закрыт при наличии несохранённых данных (без подтверждённого выхода).
    bool run(std::istream& input, std::ostream& output);
    // Копия всех операций и настроек правил для будущего сохранения.
    application::AppState snapshot() const;
    void setImportErrors(std::vector<application::ImportError> errors) { importErrors_ = std::move(errors); }

private:
    void addRule(bool exact, const std::string& text, domain::Category category);
    std::vector<std::size_t> selectedIndices() const;
    void showTransactions(std::ostream& output) const;
    bool assignCategory(std::istream& input, std::ostream& output);
    bool createRule(std::istream& input, std::ostream& output);
    void showRules(std::ostream& output) const;
    void applyRules(std::ostream& output);
    bool save(std::istream& input, std::ostream& output);
    bool exportCsv(std::istream& input, std::ostream& output);
    bool reviewPending(std::istream& input, std::ostream& output);

    std::vector<domain::Transaction>& transactions_;
    int year_;
    int month_;
    application::TransactionCategorizer categorizer_;
    application::TransactionCategorizer defaultCategorizer_;
    std::vector<application::RuleDefinition> defaults_;
    void initializeDefaults();
    bool categorize(domain::Transaction& transaction);
    // Описания в том же порядке, что правила; добавление централизовано в addRule.
    std::vector<application::RuleDefinition> descriptions_;
    SaveFunction save_;
    ExportFunction exporter_;
    std::filesystem::path database_;
    bool dirty_ = true;
    bool automaticStorage_ = false;
    bool confirmReplacement_ = false;
    BudgetMenu budgetMenu_;
    std::vector<std::string> importedContents_;
    std::vector<application::PendingOperation> pending_;
    std::vector<application::ImportError> importErrors_;
};
}
