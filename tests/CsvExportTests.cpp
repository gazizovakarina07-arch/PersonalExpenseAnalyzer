#include "personal_expense/infrastructure/CsvStatementExporter.h"
#include "personal_expense/infrastructure/CsvStatementImporter.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace
{
using namespace personal_expense;
using namespace domain;
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
template<class Action> void rejects(Action action)
{
    bool rejected = false;
    try { action(); } catch (const std::exception&) { rejected = true; }
    require(rejected, "invalid export/import accepted");
}
struct Temp
{
    std::filesystem::path path;
    Temp()
    {
        const auto stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        for (int i = 0; i < 100; ++i)
        {
            path = std::filesystem::temp_directory_path() / ("expense-export-" + std::to_string(stamp) + "-" + std::to_string(i));
            if (std::filesystem::create_directory(path)) return;
        }
        throw std::runtime_error("temp directory failed");
    }
    ~Temp() { std::error_code ignored; std::filesystem::remove_all(path, ignored); }
};
std::string bytes(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
void check()
{
    Temp temp;
    infrastructure::CsvStatementExporter exporter;
    infrastructure::CsvStatementImporter importer;
    const auto destination = temp.path / std::filesystem::u8path("выписка с категориями.csv");
    const std::vector<Transaction> operations{
        Transaction(Date(2026,10,1), "ИП \"Иванов\"; Сок", -12005, Account("Карта; \"Моя\""),
            Category("Еда; \"Напитки\"", CategoryType::Expense)),
        Transaction(Date(2026,10,2), "Пятерочка", -65000, Account("Карта")),
        Transaction(Date(2026,10,3), "Доход", std::numeric_limits<std::int64_t>::max(), Account("Карта"),
            Category("Доход", CategoryType::Income)),
        Transaction(Date(2026,10,4), "Граница", std::numeric_limits<std::int64_t>::min(), Account("Карта")),
        Transaction(Date(2026,9,1), "Другой месяц", -1, Account("Карта")),
        Transaction(Date(2025,10,1), "Другой год", -1, Account("Карта"))};
    require(exporter.exportMonth(destination, operations, 2026, 10) == 4, "wrong export count");
    const auto result = importer.importFile(destination);
    require(result.categoriesProvided && result.errors.empty() && result.transactions.size() == 4, "roundtrip failed");
    for (std::size_t i = 0; i < result.transactions.size(); ++i)
    {
        const auto& before = operations[i]; const auto& after = result.transactions[i];
        require(before.date().toIsoString() == after.date().toIsoString()
            && before.description() == after.description() && before.amountCents() == after.amountCents()
            && before.account().name() == after.account().name() && before.hasCategory() == after.hasCategory(),
            "roundtrip changed operation");
        if (before.hasCategory()) require(before.category()->name() == after.category()->name()
            && before.category()->type() == after.category()->type(), "roundtrip changed category");
    }
    const auto original = bytes(destination);
    require(original.find("Без категории") != std::string::npos, "missing uncategorized label");
    rejects([&] { exporter.exportMonth(destination, {}, 2026, 10); });
    require(bytes(destination) == original, "existing CSV overwritten");
    // Любой существующий файл, в том числе не CSV, остаётся нетронутым.
    const auto existing = temp.path / "original.csv";
    { std::ofstream file(existing); file << "original bank statement"; }
    rejects([&] { exporter.exportMonth(existing, operations, 2026, 10); });
    require(bytes(existing) == "original bank statement", "source file damaged");
    const auto empty = temp.path / "empty.csv";
    require(exporter.exportMonth(empty, operations, 2026, 11) == 0, "empty month exported rows");
    require(importer.importFile(empty).transactions.empty(), "empty export cannot be read");

    const auto invalid = temp.path / "invalid.csv";
    rejects([&] { exporter.exportMonth(invalid, operations, 2026, 13); });
    require(!std::filesystem::exists(invalid), "invalid month left file");
    for (const std::string description : {std::string("Текст\nПеренос"), std::string("bad\0text", 8), std::string(1, char(0xFF))})
    {
        std::vector<Transaction> bad{Transaction(Date(2026,10,1), description, -1, Account("Карта"))};
        rejects([&] { exporter.exportMonth(invalid, bad, 2026, 10); });
        require(!std::filesystem::exists(invalid), "invalid text left file");
    }
    const std::vector<Transaction> legacy{Transaction(Date(2026,10,1), "Текст", -1, Account("Карта"),
        Category("Без категории", CategoryType::Expense))};
    rejects([&] { exporter.exportMonth(invalid, legacy, 2026, 10); });
    require(!std::filesystem::exists(invalid), "reserved legacy category silently exported");
    rejects([&] { exporter.exportMonth(temp.path / "missing" / "file.csv", operations, 2026, 10); });

    std::istringstream mixed("date;description;amount;account;category\n"
        "2026-10-01;А;-1.00;Карта;\n"
        "2026-10-01;Б;-1.00;Карта;Без категории\n"
        "2026-10-01;В;1.00;Карта;Подарки\n"
        "2026-10-01;Г;-1.00;Карта\n");
    const auto partial = importer.importStream(mixed);
    require(partial.errors.size() == 2 && partial.errors[0].line == 2 && partial.errors[1].line == 5,
        "five-column row errors incorrect");
    require(!partial.transactions[0].hasCategory()
        && partial.transactions[1].category()->type() == CategoryType::Income, "five-column category parsing failed");
}
}
int main()
{
    try { check(); std::cout << "PASSED: CSV export tests\n"; return 0; }
    catch (const std::exception& error) { std::cerr << "FAILED: " << error.what() << '\n'; return 1; }
}
