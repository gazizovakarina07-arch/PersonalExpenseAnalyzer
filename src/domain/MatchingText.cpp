#include "personal_expense/domain/MatchingText.h"
#include <codecvt>
#include <locale>
#include <stdexcept>

namespace personal_expense::domain
{
std::u32string matchingText(const std::string& utf8)
{
    std::u32string result;
    try { result = std::wstring_convert<std::codecvt_utf8<char32_t>, char32_t>{}.from_bytes(utf8); }
    catch (const std::range_error&) { throw std::invalid_argument("Некорректный UTF-8 в тексте правила или операции"); }
    for (auto& c : result)
    {
        if (c >= U'A' && c <= U'Z') c += U'a' - U'A';
        if (c >= U'А' && c <= U'Я') c += U'а' - U'А';
        if (c == U'Ё' || c == U'ё') c = U'е';
    }
    return result;
}
bool containsMatchingText(const std::string& description, const std::string& pattern, bool boundaries)
{
    const auto text = matchingText(description); // Получает копию описания с малыми буквами и е вместо ё; исходную операцию не меняет.
    const auto sought = matchingText(pattern); // Так же подготавливает искомый текст, чтобы сравнение было одинаковым.
    if (sought.empty()) return false;
    const auto letter = [](char32_t c) {
        return (c >= U'a' && c <= U'z') || (c >= U'а' && c <= U'я')
            || (c >= U'0' && c <= U'9') || c == U'_';
    };
    for (auto position = text.find(sought); position != std::u32string::npos; // Ищет совпадения; npos означает, что очередное совпадение не найдено.
        position = text.find(sought, position + 1))
    {
        const auto end = position + sought.size();
        if (!boundaries || ((position == 0 || !letter(text[position - 1]))
            && (end == text.size() || !letter(text[end])))) return true;
    }
    return false;
}
}
