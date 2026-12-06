#pragma once

#include "personal_expense/domain/Transaction.h"
#include "personal_expense/gui/ViewFilter.h"
#include <QWidget>
#include <vector>

class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;

namespace personal_expense::gui
{
class CategoryTotalsWidget;
// Показывает рассчитанный Report, не изменяя операции и финансовую базу.
class OverviewPage : public QWidget
{
    Q_OBJECT
public:
    explicit OverviewPage(QWidget* parent = nullptr);

    // Список принадлежит MainWindow. nullptr означает, что загрузка не удалась.
    void setTransactions(const std::vector<domain::Transaction>* transactions);
    ViewFilter filter() const;
    void setFilter(const ViewFilter& filter);

signals:
    void filterChanged();

private:
    void changeMonth(int offset);
    void periodChanged();
    void refreshReport();
    void clearValues();

    const std::vector<domain::Transaction>* transactions_ = nullptr;
    QComboBox* month_ = nullptr;
    QSpinBox* year_ = nullptr;
    QComboBox* account_ = nullptr;
    QPushButton* previous_ = nullptr;
    QPushButton* next_ = nullptr;
    QLabel* income_ = nullptr;
    QLabel* expenses_ = nullptr;
    QLabel* difference_ = nullptr;
    QLabel* count_ = nullptr;
    QLabel* message_ = nullptr;
    CategoryTotalsWidget* expenseCategories_ = nullptr;
    CategoryTotalsWidget* incomeCategories_ = nullptr;
};
}
