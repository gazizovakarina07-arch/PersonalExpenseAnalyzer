#pragma once
#include "personal_expense/application/AppState.h"
#include <QDialog>
#include <optional>

class QComboBox;
class QLineEdit;
class QLabel;
namespace personal_expense::gui
{
class BudgetDialog : public QDialog
{
public:
    BudgetDialog(const application::AppState& state, int year, int month,
        const domain::Budget* existing = nullptr, QWidget* parent = nullptr);
    const std::optional<domain::Budget>& budget() const { return budget_; }
protected:
    void accept() override;
private:
    const application::AppState& state_;
    int year_;
    int month_;
    bool editing_;
    QComboBox* category_ = nullptr;
    QLineEdit* limit_ = nullptr;
    QLabel* error_ = nullptr;
    std::optional<domain::Budget> budget_;
};
}
