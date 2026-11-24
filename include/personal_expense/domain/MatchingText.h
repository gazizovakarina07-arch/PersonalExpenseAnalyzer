#pragma once
#include <string>

namespace personal_expense::domain
{
// Только для сравнения: исходное описание и название категории не изменяются.
// Поддерживаем русский и латинский алфавиты; ё приравнивается к е.
std::u32string matchingText(const std::string& utf8);
bool containsMatchingText(const std::string& description, const std::string& pattern,
    bool wordBoundaries = false);
}
