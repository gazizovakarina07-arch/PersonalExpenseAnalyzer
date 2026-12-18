#include "personal_expense/application/StatementMerger.h"
#include "personal_expense/application/OperationEditor.h"
#include "personal_expense/infrastructure/StatementImporter.h"
#include <sstream>
#include <iostream>
#include <stdexcept>
using namespace personal_expense;
using namespace domain;
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
application::ImportResult parse(const std::string& text)
{ std::istringstream input(text); return infrastructure::StatementImporter().importStream(input); }
struct MemoryStorage : application::Storage
{
    application::AppState state;
    bool fail = false;
    void save(const application::AppState& next) override
    { if (fail) throw std::runtime_error("write failed"); state = next; }
    application::AppState load() const override { return state; }
};
int main()
{
    try
    {
        const std::string header = "date;description;amount;account\n";
        const std::string purchase = "2026-11-05;Пятерочка;-500.00;Карта\n";
        const std::string first = header + purchase + purchase;
        auto merged = application::mergeStatement({}, parse(first), first, "first.csv");
        require(merged.added == 1 && merged.pending == 1 && merged.matched == 0,
            "first identical pair must accept one and review one");
        auto state = merged.state;
        state.transactions[0].assignCategory(Category("Моя еда", CategoryType::Expense));
        state.budgets.emplace_back(Category("Продукты", CategoryType::Expense), 2026, 11, 100000);
        state.rules.push_back({application::RuleKind::Keyword,"ИП Иванов",Category("Дом",CategoryType::Expense)});
        merged = application::mergeStatement(state, parse(first), first, "renamed.csv");
        require(merged.alreadyImported && merged.state.pending.size() == 1, "same file requeued candidates");
        const std::string full = first + "2026-11-17;ИП Иванов;-100.00;Карта\n"
            "2026-11-17;ИП Иванов;-100.00;Карта\n2026-11-10;Поздняя строка;-3.00;Карта\n";
        merged = application::mergeStatement(state, parse(full), full, "full.csv");
        require(merged.matched == 2 && merged.added == 2 && merged.pending == 1
            && merged.state.pending.size() == 2, "full overlapping statement requeued old rows or lost new pair");
        require(merged.state.transactions[0].category()->name() == "Моя еда"
            && merged.state.transactions[1].category()->name() == "Дом"
            && state.transactions.size() == 1 && state.pending.size() == 1,
            "merge modified old state/categories or failed rule reuse");
        MemoryStorage storage;
        application::OperationEditor::resolveDuplicates(state, {0,0}, false, storage);
        require(state.pending.empty() && state.transactions.size() == 1
            && state.duplicateHistory.at(application::operationKey(state.transactions[0])).rejected == 1,
            "reject not recorded exactly once");
        state = storage.load();
        merged = application::mergeStatement(state, parse(full), full, "full-after-restart.csv");
        require(merged.matched == 2 && merged.pending == 1 && merged.added == 2,
            "rejected old instance returned in expanded statement");
        const auto third = first + purchase;
        merged = application::mergeStatement(state, parse(third), third, "third.csv");
        require(merged.pending == 1 && merged.added == 0 && merged.matched == 2,
            "third occurrence not distinguished from processed pair");
        state = merged.state;
        application::OperationEditor::resolveDuplicates(state, {0}, true, storage);
        state = storage.load();
        require(state.transactions.size() == 2 && state.pending.empty(), "keep not persisted");
        const auto fourth = third + purchase;
        merged = application::mergeStatement(state, parse(fourth), fourth, "fourth.csv");
        require(merged.pending == 1 && merged.matched == 3, "kept/rejected decisions not retained together");
        state = merged.state;
        storage.fail = true;
        bool failed = false;
        try { application::OperationEditor::resolveDuplicates(state, {0}, false, storage); }
        catch (const std::runtime_error&) { failed = true; }
        require(failed && state.pending.size() == 1 && state.transactions.size() == 2,
            "failed resolution changed memory");
        failed = false;
        try { application::OperationEditor::resolveDuplicates(state, {99}, true, storage); }
        catch (const std::invalid_argument&) { failed = true; }
        require(failed, "invalid selected index accepted");
        const auto variants = header + "2026-11-05;Пятерочка;-500.00;Наличные\n"
            "2026-11-06;Пятерочка;-500.00;Карта\n2026-11-05;Другой;-500.00;Карта\n"
            "2026-11-05;Пятерочка;-501.00;Карта\n2026-11-31;Ошибка;-1.00;Карта\n";
        auto parsed = parse(variants);
        merged = application::mergeStatement(state, parsed, variants, "variants.csv");
        require(merged.added == 4 && merged.pending == 0 && parsed.errors.size() == 1,
            "different keys merged or row errors lost");
        const auto copy = "date;description;amount;account;category\n"
            "2026-12-01;Пятерочка;-7.00;Карта;Без категории\n";
        merged = application::mergeStatement(state, parse(copy), copy, "copy.csv");
        require(!merged.state.transactions.back().hasCategory(), "explicit unknown category overwritten");

        // Старая схема: 54 пересечения одного экземпляра, а не 54 новых покупок.
        application::AppState legacy;
        std::string original = header, exported = header;
        for (int i = 0; i < 54; ++i)
        {
            auto t = Transaction(Date(2026,11,5), "Магазин " + std::to_string(i), -50000, Account("Карта"));
            legacy.transactions.push_back(t); legacy.pending.push_back({t, "export.csv"});
            const auto row = "2026-11-05;Магазин " + std::to_string(i) + ";-500.00;Карта\n";
            original += row; exported += row;
        }
        legacy.importedContents = {original, exported + "\n"};
        application::upgradeDuplicateHistory(legacy);
        require(legacy.transactions.size() == 54 && legacy.pending.empty(), "legacy overlaps not reconciled");
        legacy.pending.push_back({legacy.transactions[0], "unknown.csv"});
        legacy.importedContents.clear(); legacy.duplicateHistory.clear();
        application::upgradeDuplicateHistory(legacy);
        require(legacy.pending.size() == 1, "unexplained legacy pending silently removed");
        std::cout << "PASSED: duplicate counts, decisions, overlaps and legacy reconciliation\n";
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
