#pragma once
#include "personal_expense/domain/Transaction.h"
#include "personal_expense/gui/ViewFilter.h"
#include <QAbstractTableModel>
#include <vector>

namespace personal_expense::gui
{
enum class OperationKind { All, Income, Expense };
enum class CategorySelection { All, Named, Uncategorized };
struct CategoryFilter
{
    CategorySelection selection = CategorySelection::All;
    std::string name;
};
struct TableTotals
{
    std::int64_t income = 0;
    std::int64_t expenses = 0;
    bool incomeOverflow = false;
    bool expenseOverflow = false;
};

class TransactionsTableModel : public QAbstractTableModel
{
public:
    enum Column { Date, Description, Amount, Account, Category, ColumnCount };
    enum Role { SortRole = Qt::UserRole + 1, TransactionIndexRole };
    explicit TransactionsTableModel(QObject* parent = nullptr);
    void setTransactions(const std::vector<domain::Transaction>* transactions);
    void setFilter(const ViewFilter& filter, OperationKind kind, const CategoryFilter& category = {});
    const TableTotals& totals() const noexcept { return totals_; }
    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    void rebuildRows();
    const std::vector<domain::Transaction>* transactions_ = nullptr;
    std::vector<std::size_t> rows_; // Позиции исходных операций, без копирования объектов.
    ViewFilter filter_;
    OperationKind kind_ = OperationKind::All;
    CategoryFilter category_;
    TableTotals totals_;
};
}
