#include "personal_expense/application/StatementImportService.h"
#include "personal_expense/infrastructure/SqliteStorage.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace personal_expense;
namespace fs = std::filesystem;
void require(bool ok, const char* message)
{ if (!ok) throw std::runtime_error(message); }

struct Fixture
{
    fs::path root;
    Fixture()
    {
        root = fs::current_path() / ("import-service-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
        if (!fs::create_directory(root)) throw std::runtime_error("test directory not created");
    }
    ~Fixture()
    {
        // Только файлы созданного тестового каталога; рекурсивного удаления нет.
        std::error_code error;
        for (fs::directory_iterator i(root, error), end; !error && i != end; i.increment(error))
            fs::remove(i->path(), error);
        fs::remove(root, error);
    }
    fs::path write(const fs::path& name, const std::string& text)
    {
        const auto path = root / name;
        std::ofstream file(path, std::ios::binary);
        file << text;
        if (!file) throw std::runtime_error("test CSV write failed");
        return path;
    }
};

class FailingStorage : public application::Storage
{
public:
    void save(const application::AppState&) override { throw std::runtime_error("injected save failure"); }
    application::AppState load() const override { return {}; }
};

int main()
{
    try
    {
        Fixture files;
        application::StatementImportService service;
        infrastructure::SqliteStorage storage(files.root / "profile.db");
        application::AppState state;
        state.transactions.emplace_back(domain::Date(2026,9,1), "Старая покупка", -10000, domain::Account("Карта"));
        state.rules.push_back({application::RuleKind::ExactDescription, "ИП Тест",
            domain::Category("Спорт", domain::CategoryType::Expense)});
        state.budgets.emplace_back(domain::Category("Спорт", domain::CategoryType::Expense), 2026, 12, 100000);
        const std::string header = "date;description;amount;account\n";
        const std::string first = header + "2026-11-01;Пятерочка;-500.00;Карта\n"
            "2026-11-01;Пятерочка;-500.00;Карта\n2026-10-01;Зарплата;1000.00;Карта\n";
        const auto csv = files.write(fs::u8path("выписка.csv"), first);
        auto result = service.importFile(state, csv, storage);
        require(result.saved && result.added == 2 && result.pending == 1 && result.errors.empty(), "first import failed");
        require(result.latestAddedPeriod == std::make_optional(std::make_pair(2026,11)), "latest added month wrong");
        require(state.transactions.size() == 3 && storage.load().transactions.size() == 3, "append not persisted");
        require(state.transactions[1].category()->name() == "Продукты", "default rules not applied");

        state.transactions[1].assignCategory(domain::Category("Моя еда", domain::CategoryType::Expense));
        storage.save(state);
        FailingStorage failing;
        // Повтор не вызывает запись (даже недоступное хранилище не мешает распознаванию).
        result = service.importFile(state, files.write("renamed.csv", first), failing);
        require(result.alreadyImported && !result.saved && state.transactions[1].category()->name() == "Моя еда",
            "repeat overwrote a manual category");

        const auto partial = files.write("partial.csv", header
            + "2026-11-01;Пятерочка;-500.00;Карта\n2026-12-03;ИП Тест;-700.00;Карта\n"
              "2026-11-31;Ошибка;-1.00;Карта\n");
        result = service.importFile(state, partial, storage);
        require(result.saved && result.added == 1 && result.pending == 0 && result.matched == 1
            && result.errors.size() == 1 && result.errors[0].line == 4, "partial import failed");
        require(result.latestAddedPeriod == std::make_optional(std::make_pair(2026,12)), "month chosen from a pending row");
        require(state.transactions.back().category()->name() == "Спорт" && state.budgets.size() == 1
            && state.rules.size() == 1 && storage.load().pending.size() == 1, "settings or pending lost");

        const auto copy = files.write("copy.csv", "date;description;amount;account;category\n"
            "2027-01-01;Пятерочка;-3.00;Карта;Без категории\n");
        result = service.importFile(state, copy, storage);
        require(!state.transactions.back().hasCategory(), "explicit unknown category overwritten");

        result = service.importFile(state, files.write("only-overlap.csv", header
            + "2026-11-01;Пятерочка;-500.00;Карта\n"), storage);
        require(result.saved && result.added == 0 && result.pending == 0 && result.matched == 1 && !result.latestAddedPeriod,
            "pending-only file selected a new month or was not saved");

        const auto count = state.transactions.size();
        const auto history = state.importedContents.size();
        result = service.importFile(state, files.write("invalid-rows.csv", header
            + "2026-02-30;Ошибка;-1.00;Карта\n"), failing);
        require(!result.saved && result.errors.size() == 1 && state.importedContents.size() == history,
            "all-invalid file saved history");
        result = service.importFile(state, files.write("empty.csv", header), failing);
        require(!result.saved && result.errors.empty(), "empty file saved");
        bool rejected = false;
        try { service.importFile(state, files.write("wrong.csv", "wrong header\n"), storage); }
        catch (const std::runtime_error&) { rejected = true; }
        require(rejected && state.transactions.size() == count, "bad header modified state");
        rejected = false;
        try { service.importFile(state, files.root / "missing.csv", storage); }
        catch (const std::runtime_error&) { rejected = true; }
        require(rejected, "missing file accepted");
        rejected = false;
        try { service.importFile(state, files.write("new.csv", header
            + "2027-02-01;Новая;-1.00;Карта\n"), failing); }
        catch (const std::runtime_error&) { rejected = true; }
        require(rejected && state.transactions.size() == count && state.importedContents.size() == history
            && storage.load().transactions.size() == count, "failed save changed memory or database");

        application::AppState emptyState;
        infrastructure::SqliteStorage unused(files.root / "not-created.db");
        service.importFile(emptyState, files.write("header-only.csv", header), unused);
        require(!fs::exists(files.root / "not-created.db"), "header-only import created a database");
        std::cout << "PASSED: statement import service\n";
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
