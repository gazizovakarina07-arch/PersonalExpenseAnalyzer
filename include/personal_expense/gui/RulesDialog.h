#pragma once
#include "personal_expense/application/AppState.h"
#include <QDialog>
#include <functional>

class QListWidget;
class QPushButton;
namespace personal_expense::gui
{
class RulesDialog : public QDialog
{
public:
    using Change = std::function<void(std::size_t, domain::Category)>;
    using Remove = std::function<void(std::size_t)>;
    RulesDialog(const application::AppState& state, Change change, Remove remove,
        QWidget* parent = nullptr);

private:
    void refresh();
    void edit();
    void remove();
    const application::AppState& state_;
    Change change_;
    Remove remove_;
    QListWidget* list_ = nullptr;
    QPushButton* edit_ = nullptr;
    QPushButton* removeButton_ = nullptr;
};
}
