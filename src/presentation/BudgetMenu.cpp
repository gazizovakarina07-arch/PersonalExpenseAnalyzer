#include "personal_expense/presentation/BudgetMenu.h"
#include "personal_expense/presentation/ReportPrinter.h"
#include "personal_expense/application/BudgetCalculator.h"
#include <algorithm>
#include <limits>
#include <set>
#include <tuple>
#include <stdexcept>

namespace personal_expense::presentation
{
namespace
{
bool read(std::istream& input, std::ostream& output, const char* prompt, std::string& value)
{
    output << prompt << std::flush;
    if (!std::getline(input, value)) return false;
    if (!value.empty() && value.back() == '\r') value.pop_back();
    if (value == ":отмена") throw std::invalid_argument("Действие отменено");
    return true;
}
std::int64_t parseLimit(const std::string& text)
{
    // Разбираем рубли без double: допустимы 10000, 10000.50 и 10000,50.
    const auto separator = text.find_first_of(".,");
    const auto wholeLength = separator == std::string::npos ? text.size() : separator;
    const auto fractionLength = separator == std::string::npos ? 0 : text.size() - separator - 1;
    if (wholeLength == 0 || (separator != std::string::npos && (fractionLength == 0 || fractionLength > 2)))
        throw std::invalid_argument("Введите положительную сумму в рублях, например 10000 или 10000,50");
    std::string digits = text.substr(0, wholeLength);
    if (separator != std::string::npos) digits += text.substr(separator + 1);
    digits.append(2 - fractionLength, '0');
    std::int64_t cents = 0;
    for (const char c : digits)
    {
        if (c < '0' || c > '9') throw std::invalid_argument("Сумма должна содержать цифры без знака и пробелов");
        if (cents > (std::numeric_limits<std::int64_t>::max() - (c - '0')) / 10)
            throw std::invalid_argument("Лимит слишком велик");
        cents = cents * 10 + (c - '0');
    }
    if (cents == 0) throw std::invalid_argument("Лимит должен быть больше нуля");
    return cents;
}
}

void BudgetMenu::restore(const std::vector<domain::Budget>& budgets)
{
    std::set<std::tuple<int, int, std::string>> keys;
    for (const auto& budget : budgets)
        if (!keys.emplace(budget.year(), budget.month(), budget.category().name()).second)
            throw std::invalid_argument("Повтор бюджета категории в одном месяце");
    budgets_ = budgets;
    changed_ = false;
}

void BudgetMenu::show(std::ostream& output, const std::vector<domain::Transaction>& transactions,
    int year, int month) const
{
    output << "Бюджеты за " << domain::Date(year, month, 1).toIsoString().substr(0, 7) << ":\n";
    bool any = false;
    for (const auto& budget : budgets_)
    {
        if (budget.year() != year || budget.month() != month) continue;
        any = true;
        output << budget.category().name() << " | Лимит: " << formatMoney(budget.limitCents()) << " ₽";
        try
        {
            const auto result = application::BudgetCalculator().calculate(budget, transactions);
            output << " | Потрачено: " << formatMoney(result.spentCents) << " ₽ | ";
            if (result.status == application::BudgetStatus::WithinLimit)
                output << "Осталось: " << formatMoney(result.remainingCents) << " ₽";
            else if (result.status == application::BudgetStatus::Exhausted) output << "Лимит исчерпан";
            else output << "Превышение: " << formatMoney(result.exceededCents) << " ₽";
        }
        catch (const std::overflow_error& error) { output << " | Ошибка расчёта: " << error.what(); }
        output << '\n';
    }
    if (!any) output << "На выбранный месяц бюджеты не заданы.\n";
}

bool BudgetMenu::run(std::istream& input, std::ostream& output,
    const std::vector<domain::Transaction>& transactions, int year, int month, bool automaticSave)
{
    const domain::Date period(year, month, 1);
    if (!automaticSave) output << "Для сохранения выберите 7 в основном меню.\n";
    output << "Бюджеты за " << period.toIsoString().substr(0, 7) << ":\n"
        << "1 — Установить или изменить лимит\n2 — Удалить бюджет\n3 — Показать результаты\n0 — Назад\n";
    try
    {
        std::string action, name, value;
        if (!read(input, output, "Действие: ", action)) return false;
        if (action == "0") return true;
        if (action == "3") { show(output, transactions, year, month); return true; }
        if (action != "1" && action != "2") throw std::invalid_argument("Выберите от 0 до 3");
        if (action == "1")
        {
            std::set<std::string> names;
            for (const auto& transaction : transactions)
                if (transaction.isExpense() && transaction.hasCategory()) names.insert(transaction.category()->name());
            output << "Названия категорий расходов в операциях:";
            for (const auto& existing : names) output << " «" << existing << "»";
            output << "\nВведите точное название категории расходов. Можно задать новую до появления покупок.\n";
        }
        else show(output, transactions, year, month);
        if (!read(input, output, "Категория (:отмена — назад): ", name)) return false;
        if (name == "Без категории") throw std::invalid_argument("Для бюджета нужна именованная категория расходов");
        const domain::Category category(name, domain::CategoryType::Expense);
        const auto found = std::find_if(budgets_.begin(), budgets_.end(), [&](const auto& budget) {
            return budget.year() == year && budget.month() == month && budget.category().name() == name;
        });
        if (action == "1")
        {
            if (!read(input, output, "Лимит в рублях (например 10000 или 10000,50): ", value)) return false;
            const auto limit = parseLimit(value);
            if (found == budgets_.end())
            {
                budgets_.emplace_back(category, year, month, limit);
                changed_ = true;
            }
            else if (found->limitCents() != limit)
            {
                found->setLimitCents(limit);
                changed_ = true;
            }
            output << "Лимит установлен.\n";
            show(output, transactions, year, month);
        }
        else
        {
            if (found == budgets_.end()) throw std::invalid_argument("Бюджет этой категории на выбранный месяц не найден");
            if (!read(input, output, "Удалить бюджет? 1 — да, 2 — отмена: ", value)) return false;
            if (value == "2") { output << "Удаление отменено.\n"; return true; }
            if (value != "1") throw std::invalid_argument("Выберите 1 или 2");
            budgets_.erase(found);
            changed_ = true;
            output << "Бюджет удалён.\n";
        }
    }
    catch (const std::invalid_argument& error) { output << "Сообщение: " << error.what() << '\n'; }
    return true;
}
}
