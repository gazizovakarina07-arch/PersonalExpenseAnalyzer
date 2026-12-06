#pragma once
#include "personal_expense/application/StatementImporter.h"
#include <QDialog>

namespace personal_expense::gui
{
class ImportErrorsDialog : public QDialog
{
public:
    explicit ImportErrorsDialog(const std::vector<application::ImportError>& errors,
        QWidget* parent = nullptr);
};
}
