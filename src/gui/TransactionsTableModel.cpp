#include "personal_expense/gui/TransactionsTableModel.h"
#include "personal_expense/presentation/MoneyFormatter.h"
#include <QBrush>
#include <QColor>
#include <limits>
#include <stdexcept>

namespace personal_expense::gui
{
TransactionsTableModel::TransactionsTableModel(QObject* parent) : QAbstractTableModel(parent) {}

void TransactionsTableModel::setTransactions(const std::vector<domain::Transaction>* transactions,
    const std::vector<application::PendingOperation>* pending)
{
    transactions_ = transactions;
    pending_ = transactions ? pending : nullptr;
    rebuildRows();
}

void TransactionsTableModel::setReviewOnly(bool value)
{ if (reviewOnly_ != value) { reviewOnly_ = value; rebuildRows(); } }

void TransactionsTableModel::setFilter(const ViewFilter& filter, OperationKind kind, const CategoryFilter& category)
{
    const domain::Date valid(filter.year, filter.month, 1);
    filter_ = filter;
    kind_ = kind;
    category_ = category;
    rebuildRows();
}

void TransactionsTableModel::rebuildRows()
{
    // Собираем до reset: исключение не должно оставить незавершённый сброс модели.
    std::vector<Row> selected;
    TableTotals totals;
    const auto maximum = std::numeric_limits<std::int64_t>::max();
    auto add = [maximum](std::int64_t amount, std::int64_t& sum, bool& overflow) {
        if (overflow) return;
        if (amount > maximum - sum) overflow = true;
        else sum += amount;
    };
    if (transactions_)
        for (std::size_t i = 0; !reviewOnly_ && i < transactions_->size(); ++i)
        {
            const auto& t = (*transactions_)[i];
            if (t.date().year() != filter_.year || t.date().month() != filter_.month) continue;
            if (filter_.account && t.account().name() != *filter_.account) continue;
            if (kind_ == OperationKind::Income && !t.isIncome()) continue;
            if (kind_ == OperationKind::Expense && !t.isExpense()) continue;
            if (category_.selection == CategorySelection::Uncategorized && t.hasCategory()) continue;
            if (category_.selection == CategorySelection::Named
                && (!t.hasCategory() || t.category()->name() != category_.name)) continue;
            selected.push_back({i, false}); // Запоминает индекс принятой операции; false отличает её от ожидающего экземпляра.
            // Считаем только отобранные строки. Переполнение итога не скрывает сами операции.
            const auto amount = t.amountCents();
            if (t.isIncome()) add(amount, totals.income, totals.incomeOverflow);
            else if (amount == std::numeric_limits<std::int64_t>::min()) totals.expenseOverflow = true;
            else add(-amount, totals.expenses, totals.expenseOverflow);
        }
    if (pending_)
        for (std::size_t i = 0; i < pending_->size(); ++i)
        {
            const auto& t = (*pending_)[i].transaction;
            if (!reviewOnly_)
            {
                if (t.date().year() != filter_.year || t.date().month() != filter_.month) continue;
                if (filter_.account && t.account().name() != *filter_.account) continue;
                if (kind_ == OperationKind::Income && !t.isIncome()) continue;
                if (kind_ == OperationKind::Expense && !t.isExpense()) continue;
                if (category_.selection == CategorySelection::Uncategorized && t.hasCategory()) continue;
                if (category_.selection == CategorySelection::Named
                    && (!t.hasCategory() || t.category()->name() != category_.name)) continue;
            }
            selected.push_back({i, true}); // Ожидающие строки никогда не увеличивают итоги.
        }
    if (selected.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw std::overflow_error("Слишком много строк для таблицы");
    beginResetModel(); // Уведомляет Qt о смене набора строк: представление должно запросить новые данные.
    rows_ = std::move(selected);
    totals_ = totals;
    endResetModel();
}

int TransactionsTableModel::rowCount(const QModelIndex& parent) const
{ return parent.isValid() ? 0 : static_cast<int>(rows_.size()); }

int TransactionsTableModel::columnCount(const QModelIndex& parent) const
{ return parent.isValid() ? 0 : ColumnCount; }

QVariant TransactionsTableModel::data(const QModelIndex& index, int role) const
{
    if (!transactions_ || !index.isValid() || index.row() < 0 || index.row() >= rowCount()
        || index.column() < 0 || index.column() >= ColumnCount) return {};
    const auto row = rows_[static_cast<std::size_t>(index.row())];
    // Снимок мог обновиться перед сбросом модели: старый индекс уже не действует.
    if (row.pending && (!pending_ || row.index >= pending_->size())) return {};
    if (!row.pending && row.index >= transactions_->size()) return {};
    const auto& t = row.pending ? (*pending_)[row.index].transaction : (*transactions_)[row.index];
    if (role == TransactionIndexRole) return QVariant::fromValue(static_cast<qulonglong>(row.index));
    if (role == PendingRole) return row.pending;
    if (row.pending && role == Qt::BackgroundRole) return QBrush(QColor("#fff0f0")); // Возвращает розовый фон для возможного повтора, когда Qt запрашивает оформление.
    if (row.pending && role == Qt::ForegroundRole) return QBrush(QColor("#b42318"));
    if (row.pending && role == Qt::ToolTipRole)
        return QString("Возможный повтор. До решения не учитывается в итогах.\nФайл: ")
            + QString::fromStdString((*pending_)[row.index].sourceName);
    if (role == Qt::TextAlignmentRole && index.column() == Amount)
        return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
    if (role == Qt::ForegroundRole && index.column() == Amount)
        return QBrush(QColor(t.isIncome() ? "#16834b" : "#17233b"));
    if (role == SortRole && index.column() == Amount)
        return QVariant::fromValue(static_cast<qlonglong>(t.amountCents()));
    if (role != Qt::DisplayRole && role != Qt::ToolTipRole && role != SortRole) return {};
    switch (index.column())
    {
    case Date: return QString::fromStdString(t.date().toIsoString());
    case Description: return QString::fromStdString(t.description()); // Qt запрашивает ячейку, модель возвращает описание соответствующей операции.
    case Amount:
        return (t.isIncome() ? "+" : "")
            + QString::fromStdString(presentation::formatMoney(t.amountCents())) + " ₽";
    case Account: return QString::fromStdString(t.account().name());
    case Status: return row.pending ? QString("Возможный повтор") : QString("Учтена");
    case Category:
        if (!t.hasCategory()) return QString("Без категории");
        if (t.category()->name() == "Без категории") return QString("Без категории (название категории)");
        return QString::fromStdString(t.category()->name());
    default: return {};
    }
}

QVariant TransactionsTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole) return {};
    if (orientation == Qt::Vertical) return section + 1;
    switch (section)
    {
    case Date: return QString("Дата");
    case Description: return QString("Описание");
    case Amount: return QString("Сумма");
    case Account: return QString("Счёт");
    case Category: return QString("Категория");
    case Status: return QString("Статус");
    default: return {};
    }
}
}
