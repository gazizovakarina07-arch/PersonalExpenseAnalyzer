#include "personal_expense/gui/ExportDialog.h"
#include "personal_expense/infrastructure/CsvStatementExporter.h"
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <exception>
#include <filesystem>
#include <utility>

namespace personal_expense::gui
{
ExportDialog::ExportDialog(const std::vector<domain::Transaction>& transactions,
    ViewFilter filter, QWidget* parent)
    : QDialog(parent), filter_(std::move(filter))
{
    const domain::Date period(filter_.year, filter_.month, 1);
    // Собираем снимок для одного экспорта. Локальные фильтры таблицы сюда не входят.
    for (const auto& t : transactions)
        if (t.date().year() == filter_.year && t.date().month() == filter_.month
            && (!filter_.account || t.account().name() == *filter_.account))
            selected_.push_back(t);

    setWindowTitle("Экспортировать CSV");
    resize(560, 300);
    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(12);
    auto* summary = new QLabel(QString("Месяц: %1\nСчёт: %2\nОпераций: %3")
        .arg(QString::fromStdString(period.toIsoString().substr(0, 7)),
            filter_.account ? QString::fromStdString(*filter_.account) : QString("Все счета"),
            QString::number(static_cast<qulonglong>(selected_.size()))), this);
    summary->setObjectName("exportSummary");
    summary->setTextFormat(Qt::PlainText);
    summary->setWordWrap(true);
    layout->addWidget(summary);
    auto* hint = new QLabel(selected_.empty()
        ? "В этом месяце по выбранному счёту нет операций. Выберите другой месяц или счёт."
        : "Будут сохранены доходы и расходы всех категорий с вашими изменениями. "
          "Фильтры категории и вида операций в таблице не ограничивают экспорт. "
          "Выберите имя нового файла — существующие файлы не заменяются.", this);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* fileRow = new QHBoxLayout;
    path_ = new QLineEdit(this);
    path_->setObjectName("exportPath");
    path_->setReadOnly(true); // Пользователь выбирает файл, а не набирает путь.
    path_->setPlaceholderText("Файл ещё не выбран");
    path_->setAccessibleName("Файл экспорта");
    fileRow->addWidget(path_, 1);
    auto* choose = new QPushButton("Выбрать файл…", this);
    choose->setEnabled(!selected_.empty());
    fileRow->addWidget(choose);
    connect(choose, &QPushButton::clicked, this, &ExportDialog::chooseFile);
    layout->addLayout(fileRow);
    error_ = new QLabel(this);
    error_->setObjectName("exportError");
    error_->setTextFormat(Qt::PlainText);
    error_->setWordWrap(true);
    error_->setStyleSheet("color: #b42318;");
    error_->hide();
    layout->addWidget(error_);
    auto* buttons = new QDialogButtonBox(this);
    buttons->addButton("Отмена", QDialogButtonBox::RejectRole);
    exportButton_ = buttons->addButton("Экспортировать", QDialogButtonBox::AcceptRole);
    exportButton_->setObjectName("exportSaveButton");
    exportButton_->setEnabled(false);
    connect(path_, &QLineEdit::textChanged, this, [this] {
        exportButton_->setEnabled(!selected_.empty() && !path_->text().isEmpty());
        error_->hide();
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &ExportDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void ExportDialog::chooseFile()
{
    const auto name = QString("expenses_%1-%2.csv")
        .arg(filter_.year, 4, 10, QChar('0')).arg(filter_.month, 2, 10, QChar('0'));
    const auto initial = path_->text().isEmpty()
        ? QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(name)
        : path_->text();
    QFileDialog picker(this, "Сохранить новую копию выписки", initial, "CSV (*.csv)");
    picker.setAcceptMode(QFileDialog::AcceptSave);
    picker.setDefaultSuffix("csv");
    // Перезапись не предлагается: exporter атомарно запрещает её и при гонке процессов.
    picker.setOption(QFileDialog::DontConfirmOverwrite);
    if (picker.exec() == QDialog::Accepted && !picker.selectedFiles().isEmpty())
        path_->setText(picker.selectedFiles().front());
}

QString ExportDialog::exportedPath() const { return path_->text(); }

void ExportDialog::accept()
{
    if (selected_.empty() || path_->text().isEmpty()) return;
    error_->hide();
    try
    {
        if (QFileInfo::exists(path_->text()))
        {
            error_->setText("Такой файл уже существует. Выберите другое имя.");
            error_->show();
            return;
        }
#ifdef _WIN32
        const auto destination = std::filesystem::path(path_->text().toStdWString());
#else
        const auto destination = std::filesystem::u8path(path_->text().toUtf8().toStdString());
#endif
        exportedCount_ = infrastructure::CsvStatementExporter().exportMonth( // CsvStatementExporter.cpp проверяет и записывает выбранные операции в новый файл.
            destination, selected_, filter_.year, filter_.month);
        QDialog::accept(); // Закрываем окно только после успешной записи всего файла.
    }
    catch (const std::exception& error)
    {
        error_->setText("Не удалось экспортировать выписку. " + QString::fromUtf8(error.what()));
        error_->show(); // Можно выбрать другое место и повторить, не открывая окно заново.
    }
}
}
