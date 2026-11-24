#include "personal_expense/application/DefaultRules.h"
#include "DefaultRulesData.h"
#include <sstream>
#include <stdexcept>

namespace personal_expense::application
{
std::vector<RuleDefinition> defaultRules()
{
    std::istringstream input(defaultRulesData);
    std::vector<RuleDefinition> result;
    std::string line;
    while (std::getline(input, line))
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() == '#') continue;
        const auto first = line.find(';'), second = line.find(';', first + 1);
        if (first == std::string::npos || second == std::string::npos
            || line.find(';', second + 1) != std::string::npos)
            throw std::runtime_error("Неверная строка справочника правил");
        const auto type = line.substr(0, first);
        if (type != "expense" && type != "income") throw std::runtime_error("Неверный тип стандартного правила");
        RuleDefinition rule{RuleKind::Keyword, line.substr(second + 1),
            domain::Category(line.substr(first + 1, second - first - 1),
                type == "expense" ? domain::CategoryType::Expense : domain::CategoryType::Income)};
        rule.createRule();
        result.push_back(std::move(rule));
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
