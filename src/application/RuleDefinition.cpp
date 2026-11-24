#include "personal_expense/application/RuleDefinition.h"
#include "personal_expense/domain/ExactDescriptionRule.h"
#include "personal_expense/domain/KeywordCategorizationRule.h"
#include <stdexcept>

namespace personal_expense::application
{
std::unique_ptr<domain::ICategorizationRule> RuleDefinition::createRule() const
{
    switch (kind)
    {
    case RuleKind::Keyword:
        return std::make_unique<domain::KeywordCategorizationRule>(text, category);
    case RuleKind::ExactDescription:
        return std::make_unique<domain::ExactDescriptionRule>(text, category);
    }
    throw std::invalid_argument("Неизвестный вид правила категоризации");
}
}
