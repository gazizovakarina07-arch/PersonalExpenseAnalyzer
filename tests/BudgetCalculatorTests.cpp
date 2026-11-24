#include "personal_expense/application/BudgetCalculator.h"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace personal_expense::domain;
using namespace personal_expense::application;
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
template<class Action> void overflows(Action action)
{
    try { action(); }
    catch (const std::overflow_error&) { return; }
    throw std::runtime_error("Переполнение не было отклонено");
}
int main()
{
    try
    {
        const Category food("Продукты", CategoryType::Expense);
        Budget budget(food, 2026, 11, 1000000);
        const BudgetCalculator calculator;
        auto check = [&](const BudgetResult& r, std::int64_t spent, std::int64_t remaining,
            std::int64_t excess, BudgetStatus status) {
            require(r.spentCents == spent && r.remainingCents == remaining
                && r.exceededCents == excess && r.status == status, "Неверный результат бюджета");
        };
        check(calculator.calculate(budget, {}), 0, 1000000, 0, BudgetStatus::WithinLimit);
        std::vector<Transaction> operations{
            {Date(2026,11,1), "Покупка 1", -250000, Account("Карта"), food},
            {Date(2026,11,30), "Покупка 2", -500000, Account("Наличные"), food},
            {Date(2026,10,31), "Другой месяц", -999999, Account("Карта"), food},
            {Date(2025,11,1), "Другой год", -999999, Account("Карта"), food},
            {Date(2026,12,1), "Следующий месяц", -999999, Account("Карта"), food},
            {Date(2026,11,1), "Не определено", -999999, Account("Карта")},
            {Date(2026,11,1), "Другая категория", -999999, Account("Карта"), Category("Дом", CategoryType::Expense)},
            {Date(2026,11,1), "Другое написание", -999999, Account("Карта"), Category("продукты", CategoryType::Expense)},
            {Date(2026,11,1), "Поступление", 999999, Account("Карта"), Category("Продукты", CategoryType::Income)}};
        check(calculator.calculate(budget, operations), 750000, 250000, 0, BudgetStatus::WithinLimit);
        budget.setLimitCents(750000);
        check(calculator.calculate(budget, operations), 750000, 0, 0, BudgetStatus::Exhausted);
        budget.setLimitCents(749999);
        check(calculator.calculate(budget, operations), 750000, 0, 1, BudgetStatus::Exceeded);
        // Повторный расчёт видит исправление категории; прошлый результат не кэшируется.
        operations[0].assignCategory(Category("Дом", CategoryType::Expense));
        check(calculator.calculate(budget, operations), 500000, 249999, 0, BudgetStatus::WithinLimit);
        require(operations[1].amountCents() == -500000 && budget.limitCents() == 749999,
            "Расчёт изменил исходные данные");

        const auto maximum = std::numeric_limits<std::int64_t>::max();
        const auto minimum = std::numeric_limits<std::int64_t>::min();
        std::vector<Transaction> large{{Date(2026,11,1), "Большой расход", -maximum, Account("Карта"), food}};
        const Budget largeBudget(food, 2026, 11, maximum);
        check(calculator.calculate(largeBudget, large), maximum, 0, 0, BudgetStatus::Exhausted);
        check(calculator.calculate(Budget(food, 2026, 11, 1), large), maximum, 0, maximum - 1, BudgetStatus::Exceeded);
        large.emplace_back(Date(2026,11,1), "Ещё копейка", -1, Account("Карта"), food);
        overflows([&] { calculator.calculate(largeBudget, large); });
        large = {{Date(2026,11,1), "Минимум int64", minimum, Account("Карта"), food}};
        overflows([&] { calculator.calculate(largeBudget, large); });
        // Чужая категория с огромной суммой не должна ломать расчёт выбранного бюджета.
        large[0].clearCategory();
        check(calculator.calculate(largeBudget, large), 0, maximum, 0, BudgetStatus::WithinLimit);
        large = {{Date(2025,11,1), "Другой год", minimum, Account("Карта"), food}};
        check(calculator.calculate(largeBudget, large), 0, maximum, 0, BudgetStatus::WithinLimit);
        std::cout << "Пройдены все проверки расчёта бюджета\n";
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
