#pragma once
#include "personal_expense/application/Storage.h"
#include <filesystem>

namespace personal_expense::infrastructure
{
// Открывает соединение только на время save/load. Заголовок не зависит от Windows.
class SqliteStorage : public application::Storage
{
public:
    explicit SqliteStorage(std::filesystem::path path);
    void save(const application::AppState& state) override;
    application::AppState load() const override;
private:
    std::filesystem::path path_;
};
}
