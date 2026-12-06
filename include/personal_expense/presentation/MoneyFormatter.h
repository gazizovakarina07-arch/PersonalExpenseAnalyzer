#pragma once
#include <cstdint>
#include <string>

namespace personal_expense::presentation
{
// Целые копейки -> русское денежное представление без символа валюты.
// Не изменяет исходную сумму и не использует арифметику с плавающей точкой.
std::string formatMoney(std::int64_t cents);
}
