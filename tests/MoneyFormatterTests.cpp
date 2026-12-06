#include "personal_expense/presentation/MoneyFormatter.h"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

int main()
{
    try
    {
        const std::vector<std::pair<std::int64_t, std::string>> examples{
            {0, "0,00"}, {1, "0,01"}, {-1, "-0,01"}, {9, "0,09"},
            {10, "0,10"}, {99, "0,99"}, {100, "1,00"}, {-100, "-1,00"},
            {50007, "500,07"}, {99999, "999,99"}, {100000, "1 000,00"},
            {-1234506, "-12 345,06"}, {123456789, "1 234 567,89"},
            {std::numeric_limits<std::int64_t>::max(), "92 233 720 368 547 758,07"},
            {std::numeric_limits<std::int64_t>::min(), "-92 233 720 368 547 758,08"}
        };
        for (const auto& entry : examples)
            if (personal_expense::presentation::formatMoney(entry.first) != entry.second)
                throw std::runtime_error("incorrect money format for " + std::to_string(entry.first));
        std::cout << "PASSED: exact Russian money formatting\n";
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
