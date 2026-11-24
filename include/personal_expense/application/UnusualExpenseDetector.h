#pragma once
#include "personal_expense/domain/Transaction.h"
#include <cstdint>
#include <vector>

namespace personal_expense::application
{
struct UnusualExpense
{
    std::size_t transactionIndex;
    bool aboveThreshold;
    bool aboveCategoryMedian;
    // Медиана может содержать половину копейки: не округляем при сравнении.
    std::uint64_t medianCents;
    bool medianHalfCent;
};
struct UnusualExpenseReport
{
    std::vector<UnusualExpense> expenses;
    std::size_t insufficientHistory = 0;
    std::size_t withoutCategory = 0;
};
class UnusualExpenseDetector
{
public:
    static constexpr std::uint64_t thresholdCents = 2000000;
    UnusualExpenseReport analyze(const std::vector<domain::Transaction>& transactions,
        int year, int month) const;
};
}
