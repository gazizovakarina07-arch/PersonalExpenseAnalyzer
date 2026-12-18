#include "personal_expense/domain/Budget.h"
#include <stdexcept>
#include <utility>

namespace personal_expense::domain
{
Budget::Budget(Category category, int year, int month, std::int64_t limitCents)
    : category_(std::move(category)), periodStart_(year, month, 1), limitCents_(limitCents)
{
    // Проверяем именно Expense: неизвестное значение enum тоже недопустимо.
    if (category_.type() != CategoryType::Expense)
        throw std::invalid_argument("Бюджет можно задать только для категории расходов");
    setLimitCents(limitCents); // Метод ниже проверяет положительность лимита перед его сохранением в поле.
}

const Category& Budget::category() const noexcept { return category_; }
int Budget::year() const noexcept { return periodStart_.year(); }
int Budget::month() const noexcept { return periodStart_.month(); }
std::int64_t Budget::limitCents() const noexcept { return limitCents_; }

void Budget::setLimitCents(std::int64_t limitCents)
{
    if (limitCents <= 0)
        throw std::invalid_argument("Лимит бюджета должен быть больше нуля");
    // Сначала проверка, затем изменение состояния объекта.
    limitCents_ = limitCents;
}
}
