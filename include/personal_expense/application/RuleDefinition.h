#pragma once

#include "personal_expense/domain/ICategorizationRule.h"
#include <memory>
#include <string>

namespace personal_expense::application
{
enum class RuleKind
{
    Keyword,
    ExactDescription
};

// Сохраняемые настройки правила. Здесь нет указателей на объекты в памяти.
// Порядок правил хранится порядком элементов AppState::rules.
struct RuleDefinition
{
    RuleKind kind;
    std::string text;
    domain::Category category;

    // Восстанавливает работающее полиморфное правило из его настроек.
    // Конструктор конкретного правила проверяет текст.
    std::unique_ptr<domain::ICategorizationRule> createRule() const;
};

}
