#pragma once

#include "personal_expense/application/Report.h"
#include "personal_expense/domain/Category.h"
#include <QWidget>

class QLabel;
class QVBoxLayout;

namespace personal_expense::gui
{
// Визуализация готовых итогов: не читает базу и не пересчитывает операции.
class CategoryTotalsWidget : public QWidget
{
public:
    explicit CategoryTotalsWidget(domain::CategoryType type, QWidget* parent = nullptr);
    void showReport(const application::Report& report);
    void clear();

private:
    domain::CategoryType type_;
    QLabel* emptyMessage_ = nullptr;
    QVBoxLayout* rows_ = nullptr;
};
}
