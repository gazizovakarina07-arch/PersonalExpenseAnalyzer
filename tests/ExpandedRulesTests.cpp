#include "personal_expense/application/DefaultRules.h"
#include "personal_expense/domain/MatchingText.h"
#include "personal_expense/domain/KeywordCategorizationRule.h"
#include "personal_expense/domain/ExactDescriptionRule.h"
#include "personal_expense/application/StatementMerger.h"
#include <iostream>
#include <set>
#include <stdexcept>

using namespace personal_expense;
using namespace domain;
void require(bool ok, const char* reason) { if (!ok) throw std::runtime_error(reason); }
Transaction operation(const std::string& text, std::int64_t amount = -100)
{ return {Date(2026, 11, 1), text, amount, Account("Карта")}; }
int main()
{
    try
    {
        require(matchingText("ЁЖ ABC Я") == matchingText("еж abc я"), "Russian/ASCII folding failed");
        require(matchingText("Яндекс") != matchingText("Yandex"), "unexpected transliteration");
        ExactDescriptionRule exact("ПЯТЁРОЧКА", Category("Еда", CategoryType::Expense));
        require(exact.matches(operation("пятерочка")) && !exact.matches(operation("пятерочка №1")), "exact semantics failed");
        KeywordCategorizationRule word("Магнит", Category("Еда", CategoryType::Expense), true);
        require(word.matches(operation("Оплата: МАГНИТ №123"))
            && !word.matches(operation("Магнитогорск")) && !word.matches(operation("Электромагнит"))
            && !word.matches(operation("Магнит123")), "merchant boundary failed");
        require(word.matches(operation("Магнитогорск / Магнит")), "later valid match ignored");
        KeywordCategorizationRule partial("Подар", Category("Подарки", CategoryType::Income));
        require(partial.matches(operation("ПОДАРОК", 100)), "user substring semantics changed");

        const auto defaults = application::defaultRules();
        std::set<std::u32string> keys;
        for (const auto& rule : defaults)
            require(keys.insert(matchingText(rule.text)).second, "duplicate default pattern");
        require(defaults.size() >= 150, "catalogue too small");
        const std::vector<std::pair<std::string, std::string>> examples = {
            {"ПЯТЁРОЧКА №1", "Продукты"}, {"перекрёсток", "Продукты"},
            {"magnit №55", "Продукты"}, {"магнит косметик", "Красота и уход"},
            {"ГОРЗДРАВ", "Здоровье"}, {"Мосгортранс", "Транспорт"},
            {"yandex taxi", "Такси"}, {"ЛУКОЙЛ АЗС", "Автомобиль"},
            {"burger king", "Кафе и рестораны"}, {"МЕГАФОН", "Связь и интернет"},
            {"Мосэнергосбыт", "Коммунальные услуги"}, {"zolla", "Одежда и обувь"},
            {"Лемана ПРО", "Дом и ремонт"}, {"DNS", "Техника"}, {"Читай-город", "Книги"},
            {"Оплата обучения", "Образование"}, {"Спортмастер", "Спорт"},
            {"Кинотеатр", "Развлечения"}, {"Яндекс Плюс", "Подписки"},
            {"Ветеринарная клиника", "Животные"}, {"Аэрофлот", "Путешествия"},
            {"Штраф ГИБДД", "Налоги и штрафы"}, {"Комиссия за перевод", "Банковские комиссии"}};
        std::vector<Transaction> values;
        for (const auto& e : examples) values.push_back(operation(e.first));
        for (const auto& text : {"ИП Иванов", "OZON", "Wildberries", "Перевод другу", "Магнитогорск", "Победа", "Яндекс"})
            values.push_back(operation(text));
        values.push_back(operation("Возврат Пятерочка", 100));
        const auto unknownEnd = values.size();
        const std::vector<std::pair<std::string, std::string>> incomes = {
            {"ЗАРАБОТНАЯ ПЛАТА за ноябрь", "Зарплата"}, {"Выплата пенсии", "Пенсия"},
            {"Зачисление стипендии", "Стипендия"}, {"Проценты по вкладу", "Проценты"},
            {"Выплата кэшбэка", "Кэшбэк"}};
        for (const auto& e : incomes) values.push_back(operation(e.first, 100));
        application::ImportResult imported;
        imported.transactions = values;
        const auto initial = application::mergeStatement({}, imported, "catalogue-test", "test.csv");
        values = initial.state.transactions;
        for (std::size_t i = 0; i < examples.size(); ++i)
            require(values[i].hasCategory() && values[i].category()->name() == examples[i].second, "wrong expense category");
        for (std::size_t i = examples.size(); i < unknownEnd; ++i)
            require(!values[i].hasCategory(), "ambiguous/sign mismatch classified");
        for (std::size_t i = 0; i < incomes.size(); ++i)
            require(values[unknownEnd + i].hasCategory() && values[unknownEnd + i].category()->name() == incomes[i].second, "wrong income category");
        require(initial.state.rules.empty(), "standard catalogue leaked into user storage");

        std::vector<Transaction> custom{operation("ПЯТЁРОЧКА"), operation("Пятерочка")};
        custom[1].assignCategory(Category("Ручная", CategoryType::Expense));
        std::vector<application::RuleDefinition> old{
            {application::RuleKind::Keyword, "Пятерочка", Category("Продукты", CategoryType::Expense)},
            {application::RuleKind::Keyword, "Аптека", Category("Здоровье", CategoryType::Expense)},
            {application::RuleKind::ExactDescription, "Зачисление зарплаты", Category("Зарплата", CategoryType::Income)},
            {application::RuleKind::ExactDescription, "пятерочка", Category("Мой выбор", CategoryType::Expense)}};
        application::AppState previous;
        previous.rules = application::reusableUserRules(old);
        imported.transactions = custom;
        const auto overridden = application::mergeStatement(previous, imported, "override-test", "custom.csv");
        custom = overridden.state.transactions;
        require(custom[0].category()->name() == "Мой выбор" && custom[1].category()->name() == "Ручная", "priority/manual preservation failed");
        require(overridden.state.rules.size() == 1, "legacy default conversion failed");
        // Старые операции не перекатегоризируются при импорте новых.
        application::AppState state{{operation("Магнит")}, old};
        imported.transactions = {operation("ГОРЗДРАВ")};
        const auto extended = application::mergeStatement(state, imported, "another-file", "new.csv");
        require(!extended.state.transactions[0].hasCategory(), "existing data recategorized");
        std::cout << "PASSED: expanded rules, " << defaults.size() << " defaults\n";
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
