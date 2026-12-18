#pragma once
#include "personal_expense/domain/Transaction.h"
#include "personal_expense/application/AppState.h"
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
    enum Column { Date, Description, Amount, Account, Category, Status, ColumnCount };
    enum Role { SortRole = Qt::UserRole + 1, TransactionIndexRole, PendingRole };
    explicit TransactionsTableModel(QObject* parent = nullptr);
    void setTransactions(const std::vector<domain::Transaction>* transactions,
        const std::vector<application::PendingOperation>* pending = nullptr);
    void setReviewOnly(bool value);
    void setFilter(const ViewFilter& filter, OperationKind kind, const CategoryFilter& category = {});
    const TableTotals& totals() const noexcept { return totals_; }
    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    void rebuildRows();
    const std::vector<domain::Transaction>* transactions_ = nullptr;
    struct Row { std::size_t index; bool pending; };
    std::vector<Row> rows_; // Отдельно различаем индексы принятых и ожидающих операций.
    const std::vector<application::PendingOperation>* pending_ = nullptr;
    bool reviewOnly_ = false;
    ViewFilter filter_;
    OperationKind kind_ = OperationKind::All;
    CategoryFilter category_;
    TableTotals totals_;
};
}
