#include "personal_expense/application/ReportGenerator.h"
#include "personal_expense/application/StatementMerger.h"
#include "personal_expense/application/TransactionCategorizer.h"
#include "personal_expense/domain/ExactDescriptionRule.h"
#include "personal_expense/domain/KeywordCategorizationRule.h"
#include "personal_expense/infrastructure/CsvStatementImporter.h"
#include "personal_expense/infrastructure/CsvStatementExporter.h"
#include "personal_expense/infrastructure/SqliteStorage.h"
#include "personal_expense/infrastructure/AppPaths.h"
#include "personal_expense/presentation/ReportPrinter.h"
#include "personal_expense/presentation/ConsoleMenu.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <iterator>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace
{
int run(const std::filesystem::path& path, const std::string& period, bool reportOnly, bool loadDatabase,
    const std::filesystem::path& automaticDatabase = {}, const std::filesystem::path& rulesSource = {})
{
    using namespace personal_expense;
    using namespace personal_expense::domain;
    try
    {
        if (period.size() != 7 || period[4] != '-')
            throw std::invalid_argument("Месяц нужно указать в формате YYYY-MM");
        for (std::size_t i = 0; i < period.size(); ++i)
            if (i != 4 && (period[i] < '0' || period[i] > '9'))
                throw std::invalid_argument("Месяц нужно указать в формате YYYY-MM");
        const Date periodDate(std::stoi(period.substr(0, 4)),
            std::stoi(period.substr(5, 2)), 1);
        application::AppState state;
        bool partialImport = false;
        const presentation::ConsoleMenu::SaveFunction save = [automaticDatabase](const std::filesystem::path& database,
            const application::AppState& snapshot)
        {
            if (!automaticDatabase.empty()) std::filesystem::create_directories(database.parent_path());
            infrastructure::SqliteStorage(database).save(snapshot);
        };
        const presentation::ConsoleMenu::ExportFunction exporter = [](const std::filesystem::path& destination,
            const std::vector<Transaction>& operations, int year, int month)
        { return infrastructure::CsvStatementExporter().exportMonth(destination, operations, year, month); };
        std::unique_ptr<presentation::ConsoleMenu> menu;
        if (loadDatabase)
        {
            state = infrastructure::SqliteStorage(path).load();
            if (automaticDatabase.empty()) std::cout << "Загружено операций из базы: " << state.transactions.size()
                << "\nЗагружено правил: " << state.rules.size() << '\n';
            menu = std::make_unique<presentation::ConsoleMenu>(state,
                periodDate.year(), periodDate.month(), path, save, exporter);
            // Загрузка не запускает категоризацию: восстанавливаем именно сохранённый снимок.
        }
        else if (!automaticDatabase.empty())
        {
            if (std::filesystem::exists(automaticDatabase)) state = infrastructure::SqliteStorage(automaticDatabase).load();
            // Читаем один раз: история и импорт относятся к одному содержимому файла.
            std::ifstream file(path, std::ios::binary);
            if (!file) throw std::runtime_error("Не удалось открыть выписку");
            const std::string contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            if (file.bad()) throw std::runtime_error("Не удалось прочитать выписку");
            std::istringstream stream(contents);
            auto imported = infrastructure::CsvStatementImporter().importStream(stream);
            auto merged = application::mergeStatement(state, imported, contents, path.filename().u8string());
            partialImport = !imported.errors.empty();
            if (merged.alreadyImported) std::cout << "Эта выписка уже добавлена. Открыты сохранённые данные.\n";
            else
            {
                // Сначала надёжная запись всего результата; при сбое старые данные остаются.
                save(automaticDatabase, merged.state);
                state = std::move(merged.state);
                std::cout << "Добавлено операций: " << merged.added << ".\n";
                if (merged.pending) std::cout << "Возможных повторов: " << merged.pending << ". Проверить можно в пункте 11.\n";
            }
            if (partialImport) std::cout << "Не удалось добавить операций: " << imported.errors.size() << ". Подробнее — пункт 12.\n";
            menu = std::make_unique<presentation::ConsoleMenu>(state,
                periodDate.year(), periodDate.month(), automaticDatabase, save, exporter);
            menu->setImportErrors(std::move(imported.errors));
        }
        else
        {
            auto imported = infrastructure::CsvStatementImporter().importFile(path);
            std::cout << "Импортировано операций из файла: " << imported.transactions.size()
                << "\nОшибок импорта: " << imported.errors.size() << '\n';
            for (const auto& error : imported.errors)
                std::cout << "Строка " << error.line << ": " << error.message << '\n';
            partialImport = !imported.errors.empty();
            if (partialImport)
                std::cout << "Внимание: отчёт построен только по корректным строкам файла.\n";
            state.transactions = std::move(imported.transactions);
            menu = std::make_unique<presentation::ConsoleMenu>(state.transactions,
                periodDate.year(), periodDate.month(), save, exporter);
            const auto settings = rulesSource.empty()
                ? (automaticDatabase.empty() ? infrastructure::defaultDatabasePath() : automaticDatabase) : rulesSource;
            if (!rulesSource.empty() || std::filesystem::exists(settings))
            {
                // Читаем сохранение без записи. Ошибка не маскируется: нельзя незаметно потерять настройки.
                const auto previous = infrastructure::SqliteStorage(settings).load();
                menu->importUserRules(previous.rules);
                menu->importBudgets(previous.budgets);
                std::cout << "Восстановлено бюджетов: " << previous.budgets.size() << '\n';
                std::cout << "Подключено ваших сохранённых правил: " << menu->snapshot().rules.size()
                    << ". Операции прежней выписки не добавлялись.\n";
            }
            if (imported.categoriesProvided)
                std::cout << "Категории восстановлены из CSV; автоматическая категоризация не выполнялась.\n";
            else
            {
                std::cout << "Категоризация: сначала ваши правила, затем расширенный стандартный справочник.\n"
                    << "Категория по продавцу предполагаемая: состав покупки нужно проверять.\n";
                menu->applyInitialRules();
            }
        }
        if (!automaticDatabase.empty()) menu->useAutomaticStorage(automaticDatabase, false);
        const auto report = application::ReportGenerator().generate(
            state.transactions, periodDate.year(), periodDate.month());
        presentation::printReport(std::cout, report, !automaticDatabase.empty());
        if (!reportOnly && !menu->run(std::cin, std::cout)) return 3;
        return partialImport ? 2 : 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Ошибка: " << error.what() << '\n';
        return 1;
    }
}
int usage()
{
    std::cout << "Локальный анализатор расходов\n"
        << "Запуск: PersonalExpenseAnalyzer.exe <путь к CSV> <YYYY-MM> [--report]\n"
        << "Загрузка: PersonalExpenseAnalyzer.exe --load <путь к базе> <YYYY-MM> [--report]\n"
        << "Для импорта с правилами другой базы: <CSV> <YYYY-MM> --rules-from <путь к базе> [--report]\n"
        << "Изолированный тестовый сеанс без автосохранения: <CSV> <YYYY-MM> --session\n"
        << "Без --report открывается меню; с --report выводится только отчёт.\n"
        << "Пример: PersonalExpenseAnalyzer.exe data/demo_statement.csv 2026-10\n"
        << "Путь с пробелами заключите в двойные кавычки.\n";
    return 1;
}

// Стартовое меню отвечает только за выбор источника и периода.
// Обработка операций остаётся в прежнем сеансе ConsoleMenu.
int startMenu()
{
    std::cout << "Локальный анализатор расходов\n";
    for (;;)
    {
        std::cout << "\n1 — Мои данные\n2 — Добавить выписку\n0 — Выход\nВыбор: " << std::flush;
        std::string choice;
        if (!std::getline(std::cin, choice)) return 0;
        if (!choice.empty() && choice.back() == '\r') choice.pop_back();
        if (choice == "0") return 0;
        if (choice != "1" && choice != "2")
        { std::cout << "Выберите 0, 1 или 2.\n"; continue; }
        try
        {
            const auto database = personal_expense::infrastructure::defaultDatabasePath();
            std::filesystem::path source = database;
            if (choice == "1" && !std::filesystem::exists(database))
            { std::cout << "Сохранённых данных пока нет. Добавьте выписку.\n"; continue; }
            std::string value;
            if (choice == "2")
            {
                std::cout << "Файл выписки (:отмена — назад): " << std::flush;
                if (!std::getline(std::cin, value)) return 0;
                if (!value.empty() && value.back() == '\r') value.pop_back();
                if (value == ":отмена") continue;
                // При копировании пути из Проводника могут появиться внешние кавычки.
                if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
                    value = value.substr(1, value.size() - 2);
                if (value.empty()) throw std::invalid_argument("Введите путь к CSV");
                source = std::filesystem::u8path(value);
            }
            std::cout << "Месяц отчёта YYYY-MM (:отмена — назад): " << std::flush;
            if (!std::getline(std::cin, value)) return 0;
            if (!value.empty() && value.back() == '\r') value.pop_back();
            if (value == ":отмена") continue;
            const int result = run(source, value, false, choice == "1", database);
            // После ошибки открытия/периода предлагаем повторить выбор.
            if (result != 1) return result;
        }
        catch (const std::exception& error)
        { std::cout << "Ошибка: " << error.what() << '\n'; }
    }
}

int arguments(const std::vector<std::filesystem::path>& args)
{
    if (args.empty()) return startMenu();
    const bool load = !args.empty() && args[0] == "--load";
    const std::size_t offset = load ? 1 : 0;
    if (args.size() < offset + 2) return usage();
    bool reportOnly = false;
    bool isolatedSession = false;
    std::filesystem::path rulesSource;
    for (std::size_t i = offset + 2; i < args.size(); ++i)
    {
        if (args[i] == "--report" && !reportOnly) reportOnly = true;
        else if (args[i] == "--session" && !isolatedSession) isolatedSession = true;
        else if (!load && args[i] == "--rules-from" && rulesSource.empty() && i + 1 < args.size())
            rulesSource = args[++i];
        else return usage();
    }
    if (!rulesSource.empty() && !reportOnly && !isolatedSession) return usage();
    // Обычный импорт с аргументами имеет те же гарантии, что стартовое меню.
    const auto managed = !load && !reportOnly && !isolatedSession
        ? personal_expense::infrastructure::defaultDatabasePath() : std::filesystem::path{};
    return run(args[offset], args[offset + 1].u8string(), reportOnly, load, managed, rulesSource);
}
}
#ifdef _WIN32
// Широкие аргументы сохраняют русские буквы в путях Windows.
int wmain(int argc, wchar_t* argv[])
{
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    std::vector<std::filesystem::path> args;
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
    return arguments(args);
}
#else
int main(int argc, char* argv[])
{
    std::vector<std::filesystem::path> args;
    for (int i = 1; i < argc; ++i) args.push_back(std::filesystem::u8path(argv[i]));
    return arguments(args);
}
#endif
