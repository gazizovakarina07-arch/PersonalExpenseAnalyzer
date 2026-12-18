#include "personal_expense/gui/ImportErrorsDialog.h"
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QVBoxLayout>
#include <limits>
#include <stdexcept>

namespace personal_expense::gui
{
ImportErrorsDialog::ImportErrorsDialog(const std::vector<application::ImportError>& errors,
    QWidget* parent) : QDialog(parent)
{
    setWindowTitle("Ошибки выписки");
    resize(680, 420);
    auto* layout = new QVBoxLayout(this);
    auto* hint = new QLabel("Эти строки не добавлены. Исправьте их в CSV и импортируйте файл снова. "
        "Корректные строки могли быть сохранены; совпадения при повторном импорте будут проверены отдельно.", this);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    if (errors.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw std::overflow_error("Слишком много ошибок для таблицы");
    auto* table = new QTableWidget(static_cast<int>(errors.size()), 2, this);
    table->setObjectName("importErrorsTable");
    table->setHorizontalHeaderLabels({"Строка CSV", "Причина"});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    for (int i = 0; i < table->rowCount(); ++i)
    {
        const auto& error = errors[static_cast<std::size_t>(i)]; // Берёт ошибку из результата импорта в памяти; базу это окно не читает.
        table->setItem(i, 0, new QTableWidgetItem(QString::number(static_cast<qulonglong>(error.line))));
        table->setItem(i, 1, new QTableWidgetItem(QString::fromStdString(error.message))); // Показывает причину отклонения строки, сохранённую StatementImporter.cpp.
    }
    table->resizeRowsToContents();
    layout->addWidget(table, 1);
    auto* close = new QDialogButtonBox(this);
    close->addButton("Закрыть", QDialogButtonBox::RejectRole);
    connect(close, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(close);
}
}
