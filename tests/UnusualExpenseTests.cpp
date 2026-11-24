#include "personal_expense/application/UnusualExpenseDetector.h"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace personal_expense;
using namespace domain;
void require(bool ok) { if (!ok) throw std::runtime_error("unusual expense assertion failed"); }
int main()
{
    try
    {
        std::vector<Transaction> rows;
        auto add = [&](std::int64_t cents, bool categorized = true, int month = 11) {
            rows.emplace_back(Date(2026, month, 1), "Покупка", cents, Account("Карта"),
                categorized ? std::optional<Category>(Category("Продукты", cents < 0 ? CategoryType::Expense : CategoryType::Income)) : std::nullopt);
        };
        auto analyze = [&] { return application::UnusualExpenseDetector().analyze(rows, 2026, 11); };
        require(analyze().expenses.empty());
        add(-2000000, false); add(-2000001, false); add(9000000); add(-9000000, true, 12);
        auto result = analyze();
        require(result.expenses.size() == 1 && result.expenses[0].transactionIndex == 1
            && result.expenses[0].aboveThreshold && !result.expenses[0].aboveCategoryMedian);
        rows.clear();
        for (int i = 0; i < 4; ++i) add(-50000);
        add(-150001);
        require(analyze().expenses.empty()); // Недостаточно остальных покупок.
        add(-50000);
        result = analyze();
        require(result.expenses.size() == 1 && result.expenses[0].medianCents == 50000);
        rows[4] = Transaction(Date(2026,11,1), "Ровно три", -150000, Account("Другой счёт"), Category("Продукты", CategoryType::Expense));
        require(analyze().expenses.empty());
        rows.clear();
        for (int i = 0; i < 5; ++i) add(-100);
        add(-100099); require(analyze().expenses.empty());
        rows.pop_back(); add(-100100); require(analyze().expenses.size() == 1); // Ровно 1000 рублей разницы.
        rows.clear();
        for (auto cents : {50000,50000,50000,50001,50001,50001}) add(-cents);
        add(-150001); require(analyze().expenses.empty()); // Медиана 50000,5 копейки.
        rows.pop_back(); add(-150002);
        result = analyze(); require(result.expenses.size() == 1 && result.expenses[0].medianHalfCent);
        rows.back().clearCategory(); require(analyze().expenses.empty()); // Пересчёт после исправления.
        rows.clear();
        for (int i = 0; i < 5; ++i) add(-100000);
        add(-3000000);
        result = analyze(); require(result.expenses.size() == 1 && result.expenses[0].aboveThreshold && result.expenses[0].aboveCategoryMedian);
        rows.clear();
        for (int i = 0; i < 7; ++i) add(std::numeric_limits<std::int64_t>::min());
        result = analyze(); require(result.expenses.size() == 7);
        for (const auto& finding : result.expenses) require(!finding.aboveCategoryMedian);
        std::cout << "PASSED: unusual expenses\n";
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
