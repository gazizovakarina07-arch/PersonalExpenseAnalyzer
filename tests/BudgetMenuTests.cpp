#include "personal_expense/presentation/BudgetMenu.h"
#include "personal_expense/presentation/ConsoleMenu.h"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <limits>

using namespace personal_expense;
using namespace domain;
void require(bool ok, const char* reason) { if (!ok) throw std::runtime_error(reason); }
int main()
{
    try
    {
        std::vector<Transaction> operations{
            {Date(2026,11,1), "Покупка", -65000, Account("Карта"), Category("Продукты", CategoryType::Expense)},
            {Date(2026,11,2), "Покупка", -35000, Account("Наличные"), Category("Продукты", CategoryType::Expense)}};
        presentation::BudgetMenu menu;
        auto run = [&](const std::string& commands, int month = 11) {
            std::istringstream input(commands); std::ostringstream output;
            menu.run(input, output, operations, 2026, month);
            return output.str();
        };
        auto show = [&](int month = 11) {
            std::ostringstream output; menu.show(output, operations, 2026, month); return output.str();
        };
        require(show().find("не заданы") != std::string::npos, "empty budgets failed");
        run("1\nПродукты\n1200,50\n");
        require(show().find("Осталось: 200,50") != std::string::npos, "comma amount or all accounts failed");
        run("1\nПродукты\n1000\n");
        require(show().find("Лимит исчерпан") != std::string::npos && show().find("1 200,50") == std::string::npos, "update created duplicate");
        run("1\nПродукты\n999.99\n");
        require(show().find("Превышение: 0,01") != std::string::npos, "dot amount exceeded failed");
        const auto before = show();
        for (const auto& amount : {"", "0", "-1", "+1", "1e3", "1 000", "1,234", ".5", "1.", "1,2.3", "92233720368547758.08"})
        {
            run(std::string("1\nПродукты\n") + amount + "\n");
            require(show() == before, "invalid amount changed budget");
        }
        run("1\nПродукты\n:отмена\n");
        run("1\nПродукты\n"); // EOF до получения лимита.
        run("2\nПродукты\n2\n");
        run("2\nПродукты\n");
        require(show() == before, "cancel/EOF changed budget");
        run("1\nБез категории\n100\n");
        run("1\n   \n100\n");
        require(show() == before, "invalid category added");
        run("1\nПродукты\n10.5\n", 12);
        require(show() == before && show(12).find("Осталось: 10,50") != std::string::npos, "months mixed");
        run("2\nПродукты\n1\n");
        require(show().find("не заданы") != std::string::npos && !menu.empty(), "delete affected other month");
        run("2\nПродукты\n1\n", 12);
        require(menu.empty(), "all budgets deletion failed");
        run("1\nДом\n92233720368547758.07\n");
        require(show().find("92 233 720 368 547 758,07") != std::string::npos, "max limit not exact");
        run("1\nПродукты\n0,01\n");
        operations[0].assignCategory(Category("Дом", CategoryType::Expense));
        require(show().find("Превышение: 349,99") != std::string::npos, "category change not reflected");
        operations.emplace_back(Date(2026,11,3), "Большой расход", std::numeric_limits<std::int64_t>::min(), Account("Карта"), Category("Дом", CategoryType::Expense));
        require(show().find("Ошибка расчёта:") != std::string::npos
            && show().find("Превышение: 349,99") != std::string::npos, "overflow hid other budgets");

        // Сохранение включает бюджеты; повторное открытие не помечает их изменёнными.
        application::AppState state;
        application::AppState saved;
        int saves = 0;
        presentation::ConsoleMenu console(state, 2026, 11, "unused-budget-test.db",
            [&](const auto&, const auto& snapshot) { ++saves; saved = snapshot; });
        std::istringstream input("9\n1\nПродукты\n1000\n7\n0\n");
        std::ostringstream output;
        require(console.run(input, output), "clean exit failed");
        require(saves == 1 && saved.budgets.size() == 1 && saved.budgets[0].limitCents() == 100000, "budget not saved");
        presentation::ConsoleMenu restored(saved, 2026, 11, "unused-budget-test.db",
            [&](const auto&, const auto& snapshot) { ++saves; saved = snapshot; });
        std::istringstream unchanged("9\n3\n9\n1\nПродукты\n1000\n0\n");
        std::ostringstream restoredOutput;
        require(restored.run(unchanged, restoredOutput), "unchanged budget became dirty");
        require(saves == 1 && restoredOutput.str().find("Осталось: 1 000,00") != std::string::npos, "budget not restored");
        presentation::ConsoleMenu deleting(saved, 2026, 11, "unused-budget-test.db",
            [&](const auto&, const auto& snapshot) { ++saves; saved = snapshot; });
        std::istringstream remove("9\n2\nПродукты\n1\n0\n1\n");
        require(deleting.run(remove, output) && saves == 2 && saved.budgets.empty(), "deletion not saved on exit");
        std::cout << "Пройдены все проверки меню бюджетов\n";
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
