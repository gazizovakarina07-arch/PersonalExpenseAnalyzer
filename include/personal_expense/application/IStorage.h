#pragma once

#include "personal_expense/application/AppState.h"

namespace personal_expense::application
{
// Контракт хранения. SQL, Windows и конкретный путь к базе здесь не нужны.
// Путь будет передаваться конструктору конкретного SqliteStorage.
class IStorage
{
public:
    virtual ~IStorage() = default;

    // Сохраняет полный снимок атомарно: при ошибке прежний снимок остаётся целым.
    // Это требование к будущей реализации, а не готовое сохранение в этом файле.
    virtual void save(const AppState& state) = 0;

    // Восстанавливает операции и правила в исходном порядке.
    // Ошибка чтения/повреждение данных должны приводить к исключению,
    // а не маскироваться пустым состоянием.
    virtual AppState load() const = 0;
};

}
