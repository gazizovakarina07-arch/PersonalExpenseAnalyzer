#pragma once
#include "personal_expense/application/RuleDefinition.h"
#include <vector>

namespace personal_expense::application
{
std::vector<RuleDefinition> defaultRules();
// Старые сохранения включали три демонстрационных правила без признака происхождения.
// Только их точные исходные определения считаем стандартными при переносе настроек.
std::vector<RuleDefinition> reusableUserRules(const std::vector<RuleDefinition>& saved);
}
