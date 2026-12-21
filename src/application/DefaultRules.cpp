#include "personal_expense/application/DefaultRules.h"
#include "DefaultRulesData.h"
#include <sstream>
#include <stdexcept>

namespace personal_expense::application
{
std::vector<RuleDefinition> defaultRules()
{
    std::istringstream input(defaultRulesData); // Читает встроенный CMake текст справочника; файл txt здесь не открывается.
    std::vector<RuleDefinition> result; // Сюда складываются описания правил, а не операции пользователя.
    std::string line;
    while (std::getline(input, line)) // Получает очередную строку справочника.
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() == '#') continue;
        const auto first = line.find(';'), second = line.find(';', first + 1); // Ищет границы трёх полей: тип;категория;искомый текст.
        if (first == std::string::npos || second == std::string::npos
            || line.find(';', second + 1) != std::string::npos)
            throw std::runtime_error("Неверная строка справочника правил");
        const auto type = line.substr(0, first); // Например, из expense;Продукты;Пятерочка получает expense.
        if (type != "expense" && type != "income") throw std::runtime_error("Неверный тип стандартного правила");
        RuleDefinition rule{RuleKind::Keyword, line.substr(second + 1), // Здесь создаётся RuleDefinition — описание настроек правила.
            domain::Category(line.substr(first + 1, second - first - 1), // RuleKind::Keyword означает способ проверки: искать текст внутри описания.

//После второго разделителя берётся “Пятерочка” — это искомый текст.
                type == "expense" ? domain::CategoryType::Expense : domain::CategoryType::Income)}; // Последнее условие превращает слово expense в значение CategoryType::Expense.
        rule.createRule(); // Временно создаёт конкретное правило для проверки настроек; этот объект здесь не сохраняется.
        result.push_back(std::move(rule)); // Переносит проверенное описание правила в список результатов.
    }
    return result;
}
std::vector<RuleDefinition> reusableUserRules(const std::vector<RuleDefinition>& saved)
{
    std::vector<RuleDefinition> result;
    for (const auto& r : saved)
    {
        const bool expense = r.category.type() == domain::CategoryType::Expense;
        const bool legacy = (r.kind == RuleKind::Keyword && expense
            && ((r.text == "Пятерочка" && r.category.name() == "Продукты")
                || (r.text == "Аптека" && r.category.name() == "Здоровье")))
            || (r.kind == RuleKind::ExactDescription && !expense
                && r.text == "Зачисление зарплаты" && r.category.name() == "Зарплата");
        if (!legacy) result.push_back(r);
    }
    return result;
}
}
