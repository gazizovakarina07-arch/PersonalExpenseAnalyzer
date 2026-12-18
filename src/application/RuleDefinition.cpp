#include "personal_expense/application/RuleDefinition.h"
#include "personal_expense/domain/ExactDescriptionRule.h"
#include "personal_expense/domain/KeywordCategorizationRule.h"
#include <stdexcept>

namespace personal_expense::application
{
std::unique_ptr<domain::CategorizationRule> RuleDefinition::createRule() const
{
    switch (kind) // По сохранённому виду настройки выбирает класс создаваемого правила.
    {
    case RuleKind::Keyword:
        return std::make_unique<domain::KeywordCategorizationRule>(text, category); // Создаёт правило поиска текста и возвращает владеющий указатель.
    case RuleKind::ExactDescription:
        return std::make_unique<domain::ExactDescriptionRule>(text, category); // Создаёт правило сравнения всего описания; категорию операции пока не меняет.
    }
    throw std::invalid_argument("Неизвестный вид правила категоризации");
}
}
