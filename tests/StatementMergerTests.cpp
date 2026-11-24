#include "personal_expense/application/StatementMerger.h"
#include "personal_expense/infrastructure/CsvStatementImporter.h"
#include <sstream>
#include <iostream>
#include <stdexcept>
using namespace personal_expense;
using namespace domain;
void require(bool condition, const char* message)
{ if (!condition) throw std::runtime_error(message); }
application::ImportResult parse(const std::string& text)
{ std::istringstream input(text); return infrastructure::CsvStatementImporter().importStream(input); }
int main()
{
    try
    {
        const std::string first = "date;description;amount;account\n2026-11-01;Пятерочка;-500.00;Карта\n2026-11-01;Пятерочка;-500.00;Карта\n";
        auto merged = application::mergeStatement({}, parse(first), first, "first.csv");
        require(merged.added == 2 && merged.pending == 0, "identical real purchases lost");
        auto previous = merged.state;
        previous.transactions[0].assignCategory(Category("Моя еда", CategoryType::Expense));
        previous.budgets.emplace_back(Category("Продукты", CategoryType::Expense), 2026, 11, 100000);
        previous.rules.push_back({application::RuleKind::Keyword,"ИП Иванов",Category("Дом",CategoryType::Expense)});
        merged = application::mergeStatement(previous, parse(first), first, "renamed.csv");
        require(merged.alreadyImported && merged.state.transactions.size() == 2
            && merged.state.transactions[0].category()->name() == "Моя еда", "repeat destroyed manual category");
        const std::string overlap = "date;description;amount;account\n2026-11-01;Пятерочка;-500.00;Карта\n2026-12-01;ИП Иванов;-100.00;Карта\n2026-11-01;Пятерочка;-500.00;Наличные\n2026-11-31;Ошибка;-10.00;Карта\n";
        auto imported = parse(overlap);
        merged = application::mergeStatement(previous, imported, overlap, "overlap.csv");
        require(imported.errors.size() == 1 && merged.added == 2 && merged.pending == 1, "overlap/partial import failed");
        require(merged.state.transactions.size() == 4 && merged.state.budgets.size() == 1
            && merged.state.rules.size() == 1 && merged.state.transactions[2].category()->name() == "Дом", "settings or old operations lost");
        require(previous.transactions.size() == 2 && previous.pending.empty(), "input mutated");
        const auto pendingState = merged.state;
        merged = application::mergeStatement(pendingState, imported, overlap, "renamed-again.csv");
        require(merged.alreadyImported && merged.state.pending.size() == 1, "pending repeated on same file");
        auto resolved = pendingState; resolved.pending.clear();
        merged = application::mergeStatement(resolved, imported, overlap, "same.csv");
        require(merged.alreadyImported && merged.state.pending.empty(), "skipped operation returned");
        const std::string copy = "date;description;amount;account;category\n2026-11-02;Пятерочка;-7.00;Карта;Без категории\n";
        merged = application::mergeStatement(previous, parse(copy), copy, "copy.csv");
        require(!merged.state.transactions.back().hasCategory(), "exported decision overwritten");
        std::cout << "PASSED: additive statement import\n";
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
