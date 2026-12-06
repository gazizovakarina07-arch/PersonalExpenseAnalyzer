#pragma once
#include <optional>
#include <string>

namespace personal_expense::gui
{
// Общий период и счёт обзора и таблицы. nullopt — все счета.
struct ViewFilter
{
    int year = 2026;
    int month = 1;
    std::optional<std::string> account;
};
}
