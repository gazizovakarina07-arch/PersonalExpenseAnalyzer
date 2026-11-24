#include "personal_expense/domain/Budget.h"
#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
using namespace personal_expense::domain;
void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}
template<class Action> void rejects(Action action)
{
    try { action(); }
    catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Ожидалось отклонение некорректного бюджета");
}
void check()
{
    const Category food("Продукты", CategoryType::Expense);
    Budget budget(food, 2026, 11, 1000000); // 10 000 рублей.
    require(budget.category().name() == "Продукты"
        && budget.category().type() == CategoryType::Expense
        && budget.year() == 2026 && budget.month() == 11 && budget.limitCents() == 1000000,
        "Бюджет не сохранил исходные значения");

    rejects([] { Budget(Category("Зарплата", CategoryType::Income), 2026, 11, 100); });
    rejects([] { Budget(Category("Ошибка", static_cast<CategoryType>(42)), 2026, 11, 100); });
    for (const auto limit : {std::int64_t{0}, std::int64_t{-1}, std::numeric_limits<std::int64_t>::min()})
    {
        rejects([&] { Budget invalid(food, 2026, 11, limit); });
        rejects([&] { budget.setLimitCents(limit); });
        require(budget.limitCents() == 1000000, "Ошибка изменения уничтожила прежний лимит");
    }
    for (const int year : {0, -1, 10000})
        rejects([&] { Budget invalid(food, year, 11, 100); });
    for (const int month : {0, -1, 13})
        rejects([&] { Budget invalid(food, 2026, month, 100); });

    // Границы допустимого периода и суммы, без преобразования в double.
    const Budget earliest(food, 1, 1, 1);
    const Budget latest(food, 9999, 12, std::numeric_limits<std::int64_t>::max());
    require(earliest.limitCents() == 1 && earliest.year() == 1 && earliest.month() == 1,
        "Минимальные значения отклонены или изменены");
    require(latest.limitCents() == std::numeric_limits<std::int64_t>::max()
        && latest.year() == 9999 && latest.month() == 12, "Максимальные значения изменены");
    budget.setLimitCents(1250050);
    require(budget.limitCents() == 1250050 && budget.category().name() == "Продукты"
        && budget.year() == 2026 && budget.month() == 11, "Изменение лимита затронуло другие поля");
    auto copy = budget;
    copy.setLimitCents(1);
    require(budget.limitCents() == 1250050, "Изменение копии затронуло исходный бюджет");
}
}
int main()
{
    try { check(); std::cout << "Пройдены все проверки Budget\n"; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
