#include "personal_expense/infrastructure/SqliteStorage.h"
#include "personal_expense/application/TransactionCategorizer.h"
#include "personal_expense/application/StatementMerger.h"
#include "personal_expense/application/OperationEditor.h"
#include "personal_expense/application/StatementImportService.h"
#ifdef _WIN32
#include <winsqlite/winsqlite3.h>
#else
#include <sqlite3.h>
#endif
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
using namespace personal_expense;
using namespace domain;
using infrastructure::SqliteStorage;
void require(bool condition, const char* message)
{ if (!condition) throw std::runtime_error(message); }
template<class Action> void rejects(Action action, const char* message)
{
    bool rejected = false;
    try { action(); } catch (const std::exception&) { rejected = true; }
    require(rejected, message);
}
// Только тестовые файлы: уникальная папка в системном temp, удаляется после проверки.
struct TemporaryDirectory
{
    std::filesystem::path path;
    TemporaryDirectory()
    {
        const auto stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        for (int attempt = 0; attempt < 100; ++attempt)
        {
            path = std::filesystem::temp_directory_path()
                / ("expense-storage-test-" + std::to_string(stamp) + "-" + std::to_string(attempt));
            if (std::filesystem::create_directory(path)) return;
        }
        throw std::runtime_error("Cannot create isolated test directory");
    }
    ~TemporaryDirectory()
    {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
};

// Низкоуровневое изменение только тестовой базы для моделирования сбоев.
void sql(const std::filesystem::path& path, const char* command)
{
    sqlite3* db = nullptr;
    const int opened = sqlite3_open(path.u8string().c_str(), &db);
    if (opened != SQLITE_OK) { sqlite3_close(db); throw std::runtime_error("test open failed"); }
    const int result = sqlite3_exec(db, command, nullptr, nullptr, nullptr);
    const std::string error = sqlite3_errmsg(db);
    sqlite3_close(db);
    if (result != SQLITE_OK) throw std::runtime_error(error);
}

application::AppState sample()
{
    application::AppState state;
    state.transactions.emplace_back(Date(2026, 9, 1), "ИП 'Иванов'; покупка", -12345,
        Account("Основная карта"), Category("Продукты", CategoryType::Expense));
    state.transactions.emplace_back(Date(2026, 10, 2), "Неизвестная операция", -1,
        Account("Наличные"));
    state.transactions.emplace_back(Date(2026, 10, 3), "Доход", std::numeric_limits<std::int64_t>::max(),
        Account("Основная карта"), Category("Продукты", CategoryType::Income));
    state.transactions.emplace_back(Date(2026, 10, 4), "Граница", std::numeric_limits<std::int64_t>::min(),
        Account("Наличные"));
    state.rules.push_back({application::RuleKind::ExactDescription, "ИП 'Иванов'; покупка",
        Category("Продукты", CategoryType::Expense)});
    state.rules.push_back({application::RuleKind::Keyword, "ИП",
        Category("Дом", CategoryType::Expense)});
    state.budgets.emplace_back(Category("Продукты", CategoryType::Expense), 2026, 11, 100000);
    state.budgets.emplace_back(Category("Продукты", CategoryType::Expense), 2026, 12, 200000);
    state.budgets.emplace_back(Category("Отпуск", CategoryType::Expense), 2027, 1, std::numeric_limits<std::int64_t>::max());
    state.importedContents = {"date;description;amount;account\nСодержимое 'файла'\n"};
    state.pending.push_back({state.transactions.front(), "исходная выписка.csv"});
    state.pending.push_back({state.transactions[1], "другая.csv"});
    return state;
}

void equal(const application::AppState& a, const application::AppState& b)
{
    require(a.duplicateHistory == b.duplicateHistory, "duplicate history differs");
    require(a.importedContents == b.importedContents && a.pending.size() == b.pending.size(), "import metadata differs");
    for (std::size_t i = 0; i < a.pending.size(); ++i)
    {
        require(a.pending[i].sourceName == b.pending[i].sourceName, "pending source differs");
        application::AppState left, right;
        left.transactions.push_back(a.pending[i].transaction);
        right.transactions.push_back(b.pending[i].transaction);
        equal(left, right);
    }
    require(a.budgets.size() == b.budgets.size(), "budget count differs");
    for (std::size_t i = 0; i < a.budgets.size(); ++i)
    {
        const auto& x = a.budgets[i]; const auto& y = b.budgets[i];
        require(x.category().name() == y.category().name() && x.category().type() == y.category().type()
            && x.year() == y.year() && x.month() == y.month() && x.limitCents() == y.limitCents(), "budget differs");
    }
    require(a.transactions.size() == b.transactions.size() && a.rules.size() == b.rules.size(), "size differs");
    for (std::size_t i = 0; i < a.transactions.size(); ++i)
    {
        const auto& x = a.transactions[i]; const auto& y = b.transactions[i];
        require(x.date().toIsoString() == y.date().toIsoString() && x.description() == y.description()
            && x.amountCents() == y.amountCents() && x.account().name() == y.account().name()
            && x.hasCategory() == y.hasCategory(), "transaction fields/order differ");
        if (x.hasCategory()) require(x.category()->name() == y.category()->name()
            && x.category()->type() == y.category()->type(), "category differs");
    }
    for (std::size_t i = 0; i < a.rules.size(); ++i)
        require(a.rules[i].kind == b.rules[i].kind && a.rules[i].text == b.rules[i].text
            && a.rules[i].category.name() == b.rules[i].category.name()
            && a.rules[i].category.type() == b.rules[i].category.type(), "rule fields/order differ");
}

void check()
{
    TemporaryDirectory temp;
    const auto path = temp.path / std::filesystem::u8path("данные с пробелом.db");
    const auto original = sample();
    {
        SqliteStorage storage(path);
        application::Storage& interface = storage;
        interface.save(original);
    }
    SqliteStorage reopened(path);
    equal(original, reopened.load());
    reopened.save(original); // Повторная запись не добавляет дубликаты.
    equal(original, reopened.load());

    // Восстановленные правила действительно работают, порядок не потерялся.
    application::TransactionCategorizer categorizer;
    for (const auto& rule : reopened.load().rules) categorizer.addRule(rule.createRule());
    auto probe = original.transactions.front(); probe.clearCategory();
    require(categorizer.categorize(probe) && probe.category()->name() == "Продукты", "restored priority broken");

    // Ошибка после DELETE и записи операций: прежний снимок должен восстановиться.
    auto invalid = original;
    invalid.transactions.clear();
    invalid.rules.push_back({application::RuleKind::Keyword, "   ", Category("Дом", CategoryType::Expense)});
    rejects([&] { reopened.save(invalid); }, "invalid rule saved");
    equal(original, reopened.load());

    // Настоящая ошибка SQLite в середине сохранения, а не только ошибка валидации.
    sql(path, "CREATE TRIGGER test_failure BEFORE INSERT ON categorization_rules BEGIN SELECT RAISE(ABORT,'test failure'); END");
    rejects([&] { reopened.save(original); }, "SQL failure ignored");
    equal(original, reopened.load());
    sql(path, "DROP TRIGGER test_failure");

    application::AppState smaller;
    smaller.transactions.push_back(original.transactions[1]);
    reopened.save(smaller);
    equal(smaller, reopened.load());
    reopened.save({}); equal({}, reopened.load());
    reopened.save(original);

    const auto missing = temp.path / "missing.db";
    rejects([&] { SqliteStorage(missing).load(); }, "missing database loaded");
    require(!std::filesystem::exists(missing), "load created missing file");
    rejects([&] { SqliteStorage(temp.path / "absent" / "db.sqlite").save(original); }, "bad directory accepted");
    const auto foreign = temp.path / "foreign.db";
    sql(foreign, "CREATE TABLE keep(value TEXT); INSERT INTO keep VALUES('untouched')");
    rejects([&] { SqliteStorage(foreign).save(original); }, "foreign database overwritten");
    // Если таблица была удалена, эта команда выдаст ошибку.
    sql(foreign, "SELECT value FROM keep");
    sql(path, "PRAGMA user_version=999");
    rejects([&] { reopened.load(); }, "unknown schema version loaded");
    rejects([&] { reopened.save(original); }, "unknown schema version overwritten");
    sql(path, "PRAGMA user_version=4"); equal(original, reopened.load());
    auto duplicate = original;
    duplicate.budgets.push_back(original.budgets.front());
    rejects([&] { reopened.save(duplicate); }, "duplicate budget accepted");
    equal(original, reopened.load());
    sql(path, "CREATE TRIGGER budget_failure BEFORE INSERT ON budgets BEGIN SELECT RAISE(ABORT,'budget failure'); END");
    rejects([&] { reopened.save(original); }, "budget SQL failure ignored");
    equal(original, reopened.load());
    sql(path, "DROP TRIGGER budget_failure");

    // Настоящая схема 1: чтение не создаёт таблицу и не обновляет версию.
    const auto legacyPath = temp.path / "legacy.db";
    SqliteStorage legacy(legacyPath);
    auto oldState = original; oldState.budgets.clear(); oldState.importedContents.clear(); oldState.pending.clear();
    application::upgradeDuplicateHistory(oldState);
    legacy.save(oldState);
    sql(legacyPath, "DROP TABLE duplicate_history; DROP TABLE budgets; DROP TABLE pending_operations; DROP TABLE imported_files; PRAGMA user_version=1");
    equal(oldState, legacy.load());
    rejects([&] { sql(legacyPath, "SELECT * FROM budgets"); }, "read migrated legacy database");
    sql(legacyPath, "CREATE TRIGGER migration_failure BEFORE INSERT ON categorization_rules BEGIN SELECT RAISE(ABORT,'migration failure'); END");
    rejects([&] { legacy.save(original); }, "migration failure ignored");
    equal(oldState, legacy.load());
    rejects([&] { sql(legacyPath, "SELECT * FROM budgets"); }, "failed migration left table");
    sql(legacyPath, "DROP TRIGGER migration_failure");
    legacy.save(original); equal(original, legacy.load());
    // Версия 2 также читается без миграции. Ошибка новой таблицы откатывает весь снимок.
    const auto v2Path = temp.path / "v2.db";
    SqliteStorage v2(v2Path);
    auto v2State = original; v2State.importedContents.clear(); v2State.pending.clear();
    application::upgradeDuplicateHistory(v2State);
    v2.save(v2State);
    sql(v2Path, "DROP TABLE duplicate_history; DROP TABLE pending_operations; DROP TABLE imported_files; PRAGMA user_version=2");
    equal(v2State, v2.load());
    rejects([&] { sql(v2Path, "SELECT * FROM imported_files"); }, "read migrated version 2");
    sql(v2Path, "CREATE TRIGGER v2_failure BEFORE INSERT ON transactions BEGIN SELECT RAISE(ABORT,'failure'); END");
    rejects([&] { v2.save(original); }, "migration should fail");
    equal(v2State, v2.load());
    rejects([&] { sql(v2Path, "SELECT * FROM imported_files"); }, "failed migration left history table");
    sql(v2Path, "DROP TRIGGER v2_failure");
    v2.save(original); equal(original, v2.load());
    sql(v2Path, "CREATE TRIGGER pending_failure BEFORE INSERT ON pending_operations BEGIN SELECT RAISE(ABORT,'failure'); END");
    rejects([&] { v2.save(original); }, "pending write failure ignored");
    equal(original, v2.load());
    // Решения сохраняются в настоящем SQLite и не возвращаются из полной выписки.
    const auto duplicateDb = temp.path / "duplicates.db";
    const auto duplicateCsv = temp.path / "duplicates.csv";
    const std::string firstPair = "date;description;amount;account\n"
        "2026-11-05;Пятерочка;-500.00;Карта\n2026-11-05;Пятерочка;-500.00;Карта\n";
    { std::ofstream file(duplicateCsv, std::ios::binary); file << firstPair; }
    SqliteStorage duplicateStorage(duplicateDb);
    application::AppState duplicateState;
    application::StatementImportService importer;
    importer.importFile(duplicateState, duplicateCsv, duplicateStorage);
    application::OperationEditor::resolveDuplicates(duplicateState, {0}, false, duplicateStorage);
    duplicateState = duplicateStorage.load();
    const auto duplicateKey = application::operationKey(duplicateState.transactions[0]);
    require(duplicateState.pending.empty() && duplicateState.duplicateHistory.at(duplicateKey).observed == 2
        && duplicateState.duplicateHistory.at(duplicateKey).rejected == 1, "restart lost rejection");
    const auto complete = firstPair + "2026-11-17;Аптека;-100.00;Карта\n2026-11-17;Аптека;-100.00;Карта\n";
    { std::ofstream file(duplicateCsv, std::ios::binary); file << complete; }
    const auto completeResult = importer.importFile(duplicateState, duplicateCsv, duplicateStorage);
    require(completeResult.matched == 2 && completeResult.pending == 1 && completeResult.added == 1,
        "complete statement recreated rejected pair");
    application::OperationEditor::resolveDuplicates(duplicateState, {0}, true, duplicateStorage);
    duplicateState = duplicateStorage.load();
    require(duplicateState.transactions.size() == 3 && duplicateState.pending.empty(), "restart lost kept operation");
    const auto safeState = duplicateState;
    sql(duplicateDb, "CREATE TRIGGER history_failure BEFORE INSERT ON duplicate_history BEGIN SELECT RAISE(ABORT,'failure'); END");
    auto invalidHistory = duplicateState;
    invalidHistory.transactions.clear();
    rejects([&] { duplicateStorage.save(invalidHistory); }, "history SQL failure ignored");
    equal(safeState, duplicateStorage.load());
    sql(duplicateDb, "DROP TRIGGER history_failure");
    invalidHistory = duplicateState;
    invalidHistory.duplicateHistory.begin()->second.rejected = -1;
    rejects([&] { duplicateStorage.save(invalidHistory); }, "invalid rejection count saved");
    equal(safeState, duplicateStorage.load());

    // Чтение схемы 3 сопоставляет старые пересечения в памяти, не изменяя файл.
    const auto v3Path = temp.path / "v3.db";
    SqliteStorage v3(v3Path);
    auto v3State = duplicateState;
    v3State.pending.push_back({v3State.transactions.back(), "old-export.csv"});
    v3State.duplicateHistory.clear();
    v3.save(v3State);
    sql(v3Path, "DROP TABLE duplicate_history; PRAGMA user_version=3");
    auto upgraded = v3.load();
    require(upgraded.transactions.size() == 3 && upgraded.pending.empty(), "legacy overlap not reconciled");
    rejects([&] { sql(v3Path, "SELECT * FROM duplicate_history"); }, "read changed schema 3");
    sql(v3Path, "CREATE TRIGGER upgrade_failure BEFORE INSERT ON transactions BEGIN SELECT RAISE(ABORT,'failure'); END");
    rejects([&] { v3.save(upgraded); }, "schema 3 migration failure ignored");
    rejects([&] { sql(v3Path, "SELECT * FROM duplicate_history"); }, "failed migration retained table");
    sql(v3Path, "DROP TRIGGER upgrade_failure");
    v3.save(upgraded); equal(upgraded, v3.load());

    sql(legacyPath, "UPDATE categories SET type=0 WHERE name='Отпуск'");
    rejects([&] { legacy.load(); }, "income budget loaded");
    sql(path, "PRAGMA foreign_keys=OFF; UPDATE transactions SET account_id=999 WHERE id=1");
    rejects([&] { reopened.load(); }, "broken foreign key silently accepted");
    const auto garbage = temp.path / "garbage.db";
    { std::ofstream file(garbage); file << "not a sqlite database"; }
    rejects([&] { SqliteStorage(garbage).load(); }, "garbage accepted");
}
}
int main()
{
    try { check(); std::cout << "PASSED: SQLite storage tests\n"; return 0; }
    catch (const std::exception& error) { std::cerr << "FAILED: " << error.what() << '\n'; return 1; }
}
