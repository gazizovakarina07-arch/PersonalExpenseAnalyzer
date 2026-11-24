#include "personal_expense/presentation/ConsoleMenu.h"
#include "personal_expense/application/IStorage.h"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <type_traits>

static_assert(std::is_abstract_v<personal_expense::application::IStorage>);
static_assert(std::has_virtual_destructor_v<personal_expense::application::IStorage>);

namespace
{
using namespace personal_expense;
using namespace domain;
void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}
std::vector<Transaction> sample()
{
    return {
        Transaction(Date(2026, 9, 1), "ИП Иванов", -100, Account("Карта")),
        Transaction(Date(2026, 10, 1), "Пятерочка", -65000, Account("Карта")),
        Transaction(Date(2026, 10, 2), "ИП Иванов", -12000, Account("Карта")),
        Transaction(Date(2026, 10, 3), "ИП Иванов", -3000, Account("Карта")),
        Transaction(Date(2026, 10, 4), "Подарок", 50000, Account("Карта"))};
}
std::string session(presentation::ConsoleMenu& menu, const std::string& commands)
{
    std::istringstream input(commands);
    std::ostringstream output;
    menu.run(input, output);
    return output.str();
}
void check()
{
    auto values = sample();
    presentation::ConsoleMenu menu(values, 2026, 10);
    menu.applyInitialRules();
    auto text = session(menu, "1\n2\n2\nЕда\n6\n0\n");
    require(values[2].category()->name() == "Еда" && !values[3].hasCategory(),
        "manual choice affected wrong transaction");
    require(!values[0].hasCategory() && text.find("2026-09-01") == std::string::npos,
        "month scope broken");
    require(text.find("Еда: 120,00") != std::string::npos, "report not refreshed");

    // Добавление само по себе не назначает категории.
    text = session(menu, "3\n2\nИП Иванов\nПродукты\n1\n4\n0\n");
    require(!values[3].hasCategory() && text.find("1 | Точно «ИП Иванов»") != std::string::npos,
        "rule creation applied silently or order incorrect");
    text = session(menu, "5\n5\n0\n");
    require(values[3].category()->name() == "Продукты" && values[2].category()->name() == "Еда",
        "rule did not apply or manual category overwritten");
    require(!values[0].hasCategory() && text.find("категории назначены: 0") != std::string::npos,
        "repeat apply or month scope broken");
    text = session(menu, "3\n1\nПодар\nПодарки\n2\n5\n0\n");
    require(values[4].hasCategory() && values[4].category()->type() == CategoryType::Income,
        "income keyword rule failed");

    // Замена уже назначенной категории, тип вычисляется по операции.
    session(menu, "2\n1\nДом\n5\n0\n");
    require(values[1].category()->name() == "Дом", "existing category cannot be replaced");

    // Неверный ввод не завершает сеанс и не меняет категорию.
    text = session(menu, "99\n2\n0\n2\n999999999999999999999999\n2\n1x\n2\n1\n   \n"
        "3\n9\n3\n2\nИП Иванов\nЕда\n7\n2\n:отмена\n4\n0\n");
    require(values[1].category()->name() == "Дом" && text.find("Выберите пункт меню") != std::string::npos
        && text.find("Действие отменено") != std::string::npos, "invalid input recovery failed");
    require(menu.snapshot().rules.size() == 2, "invalid rule was added");

    // EOF внутри действия должен завершить сеанс без частичного изменения.
    auto interrupted = sample();
    presentation::ConsoleMenu eofMenu(interrupted, 2026, 10);
    session(eofMenu, "2\n2\n");
    require(!interrupted[2].hasCategory(), "EOF changed category");
    session(eofMenu, "3\n2\nИП Иванов\nЕда\n");
    text = session(eofMenu, "4\n0\n");
    require(eofMenu.snapshot().rules.empty(), "EOF created partial rule");
    session(eofMenu, "");
    std::vector<Transaction> empty;
    presentation::ConsoleMenu emptyMenu(empty, 2026, 10);
    text = session(emptyMenu, "1\n2\n5\n6\n0\n");
    require(text.find("нет операций") != std::string::npos, "empty month failed");

    // Снимок включает все месяцы и оба вида правил в исходном порядке.
    auto state = menu.snapshot();
    require(state.transactions.size() == values.size() && state.rules.size() == 2,
        "snapshot omitted transactions or rules");
    require(state.transactions[0].date().month() == 9
        && state.transactions[1].category()->name() == "Дом",
        "snapshot lost other month or manual category");
    require(state.rules[1].kind == application::RuleKind::Keyword
        && state.rules[0].kind == application::RuleKind::ExactDescription
        && state.rules[0].text == "ИП Иванов", "snapshot lost rule order");
    auto restoredRule = state.rules[0].createRule();
    auto probe = Transaction(Date(2026, 10, 1), "ИП Иванов", -100, Account("Карта"));
    require(restoredRule->matches(probe)
        && restoredRule->category().name() == "Продукты", "exact rule reconstruction failed");
    auto restoredKeyword = state.rules[1].createRule();
    auto gift = Transaction(Date(2026, 10, 1), "Подарок", 100, Account("Карта"));
    require(restoredKeyword->matches(gift), "keyword rule reconstruction failed");
    state.transactions[1].clearCategory();
    state.rules[0].text = "Другое описание";
    require(values[1].hasCategory() && menu.snapshot().rules[0].text == "ИП Иванов",
        "snapshot changes leaked into live session");
    for (auto kind : {application::RuleKind::Keyword, application::RuleKind::ExactDescription})
    {
        bool rejected = false;
        try
        {
            application::RuleDefinition invalid{kind, "   ", Category("Еда", CategoryType::Expense)};
            invalid.createRule();
        }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "rule definition accepted blank text");
    }

    // Проверяем управление сохранением без диска через переданную функцию.
    auto savingValues = sample();
    application::AppState saved;
    int calls = 0;
    bool failSave = true;
    presentation::ConsoleMenu saving(savingValues, 2026, 10,
        [&](const std::filesystem::path&, const application::AppState& value)
        {
            ++calls;
            if (failSave) throw std::runtime_error("Тестовая ошибка записи");
            saved = value;
        });
    text = session(saving, "0\n3\n2\n2\nЕда\n7\nunused-unit-test.db\n1\n0\n2\n");
    require(calls == 1 && text.find("Тестовая ошибка записи") != std::string::npos
        && text.find("Данные сеанса остаются в памяти") != std::string::npos
        && savingValues[2].category()->name() == "Еда", "failed save lost state or exited early");
    failSave = false;
    text = session(saving, "0\n1\nunused-unit-test.db\n");
    require(calls == 2 && saved.transactions.size() == savingValues.size()
        && text.find("Состояние сохранено:") != std::string::npos, "save-and-exit failed");
    // Новый сеанс из снимка: без добавления встроенных правил и без применения к операциям.
    saved.rules.clear();
    saved.transactions.emplace_back(domain::Date(2026,10,15), "Крупная покупка", -2000001,
        domain::Account("Карта"));
    presentation::ConsoleMenu loaded(saved, 2026, 10, "unused-unit-test.db",
        [&](const std::filesystem::path&, const application::AppState& value) { ++calls; saved = value; });
    require(loaded.snapshot().rules.empty(), "load injected default rules");
    text = session(loaded, "10\n0\n");
    require(text.find("Причина: сумма превышает порог 20 000,00") != std::string::npos
        && text.find("Крупная покупка") != std::string::npos
        && text.find("1 — Сохранить и выйти") == std::string::npos && calls == 2,
        "unusual expense view missing or changed state");
    text = session(loaded, "4\n0\n");
    require(text.find("1 — Сохранить и выйти") == std::string::npos && calls == 2,
        "clean load prompted save or wrote data");
    text = session(loaded, "2\n2\nЕда\n0\n");
    require(text.find("1 — Сохранить и выйти") == std::string::npos,
        "identical category marked dirty");
    text = session(loaded, "3\n2\nИП Иванов\nДом\n1\n0\n3\n4\n0\n2\n");
    require(text.find("1 — Сохранить и выйти") != std::string::npos
        && text.find("1 | Точно «ИП Иванов»") != std::string::npos && calls == 2,
        "rule changes or return-to-menu failed");

    // Решение по совпадению сохраняется автоматически; при ошибке его можно повторно записать.
    application::AppState reviewState;
    reviewState.transactions.push_back(sample()[1]);
    reviewState.pending.push_back({sample()[1], "overlap.csv"});
    reviewState.importedContents.push_back("original contents");
    application::AppState persisted = reviewState;
    bool failReviewSave = true;
    presentation::ConsoleMenu reviewing(reviewState, 2026, 10, "unused-review.db",
        [&](const auto&, const auto& snapshot) {
            if (failReviewSave) throw std::runtime_error("Запись недоступна");
            persisted = snapshot;
        });
    reviewing.useAutomaticStorage("unused-review.db", false);
    text = session(reviewing, "11\n1\n1\n");
    require(persisted.transactions.size() == 1 && persisted.pending.size() == 1
        && reviewing.snapshot().transactions.size() == 2 && reviewing.snapshot().pending.empty()
        && text.find("Есть несохранённые изменения") != std::string::npos, "failed auto-save lost resolution");
    failReviewSave = false;
    text = session(reviewing, "7\n0\n");
    require(persisted.transactions.size() == 2 && persisted.pending.empty()
        && persisted.importedContents == reviewState.importedContents, "retry did not persist metadata");
}
}
int main()
{
    try { check(); std::cout << "PASSED: menu tests\n"; return 0; }
    catch (const std::exception& e) { std::cerr << "FAILED: " << e.what() << '\n'; return 1; }
}
