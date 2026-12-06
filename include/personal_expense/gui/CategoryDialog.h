#pragma once
#include "personal_expense/application/AppState.h"
#include <QDialog>

class QComboBox;
namespace personal_expense::gui
{
enum class CategoryDialogMode { SingleOperation, CreateRule, EditRule };
class CategoryDialog : public QDialog
{
public:
    CategoryDialog(const QString& description, domain::CategoryType type,
        const application::AppState& state, const std::optional<domain::Category>& current,
        CategoryDialogMode mode, QWidget* parent = nullptr);
    std::optional<domain::Category> selectedCategory() const { return category_; }

protected:
    void accept() override;

private:
    QComboBox* choice_ = nullptr;
    domain::CategoryType type_;
    bool creatingRule_;
    std::optional<domain::Category> category_;
};
}
