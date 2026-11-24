#pragma once

#include "personal_expense/domain/Category.h"
#include "personal_expense/domain/Date.h"
#include <cstdint>

namespace personal_expense::domain
{
// Лимит расходов одной категории за конкретный месяц, по всем счетам.
// Потраченную сумму здесь не храним: её нужно рассчитывать по операциям.
class Budget
{
public:
    Budget(Category category, int year, int month, std::int64_t limitCents);

    const Category& category() const noexcept;
    int year() const noexcept;
    int month() const noexcept;
    std::int64_t limitCents() const noexcept;

    // При неверном новом лимите прежнее значение сохраняется.
    void setLimitCents(std::int64_t limitCents);

private:
    Category category_;
    // Первое число месяца позволяет повторно использовать проверки Date.
    Date periodStart_;
    std::int64_t limitCents_;
};
}
