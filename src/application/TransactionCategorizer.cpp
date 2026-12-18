#include "personal_expense/application/TransactionCategorizer.h"

#include <stdexcept>
#include <utility>

namespace personal_expense::application
{

void TransactionCategorizer::addRule(
    std::unique_ptr<domain::CategorizationRule> rule)
{
    // nullptr не содержит объекта: вызывать его методы нельзя.
    if (!rule)
    {
        throw std::invalid_argument("Нельзя добавить пустое правило");
    }

    // unique_ptr не копируется. Переносим владение в конец списка.
    rules_.push_back(std::move(rule)); // Сохраняет правило; порядок добавления определяет приоритет.
}

bool TransactionCategorizer::categorize(domain::Transaction& transaction) const
{
    // Сохраняем в том числе выбор, сделанный пользователем вручную.
    if (transaction.hasCategory()) // Transaction.cpp сообщает, назначена ли категория; существующее назначение сохраняется.
    {
        return false;
    }

    // Перебираем умные указатели без копирования, в порядке добавления.
    for (const auto& rule : rules_) // Берёт правила по очереди; первое совпадение завершит поиск.
    {
        // Виртуальный вызов выбирает реализацию конкретного правила.
        if (rule->matches(transaction)) // Вызывает matches() конкретного класса: KeywordCategorizationRule.cpp либо ExactDescriptionRule.cpp.
        {
            // Transaction дополнительно проверяет корректность категории.
            transaction.assignCategory(rule->category()); // Получает категорию правила и передаёт в Transaction.cpp для проверки и записи.
            return true; // Остальные правила уже не проверяются.
        }
    }

    // Операция остаётся без категории, но не удаляется и не теряется.
    return false;
}

}
