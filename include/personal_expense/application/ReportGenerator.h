#pragma once
#include "personal_expense/domain/Transaction.h"
#include "personal_expense/application/Report.h"
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace personal_expense::application
{
class ReportGenerator
{
public:
    // Только расчёт. При переполнении положительных итогов бросает overflow_error.
    Report generate(const std::vector<domain::Transaction>& transactions,
        int year, int month) const;
};
}
