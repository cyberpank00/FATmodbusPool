#pragma once

#include <QDialog>

#include "model/RegisterEntry.h"

class QSpinBox;
class QLineEdit;
class QCheckBox;
class QComboBox;

class AddRegisterDialog : public QDialog {
    Q_OBJECT
public:
    explicit AddRegisterDialog(QWidget *parent = nullptr);

    void setEntry(const RegisterEntry &e);
    RegisterEntry entry() const;

    // "Add further registers of the same kind" checkbox state.
    bool addFurther() const;

    // Prepare the dialog for adding the next consecutive register.
    void prepareNext();

    // Hide the "add further" option (e.g. when editing an existing register).
    void setAddFurtherVisible(bool visible);

private:
    QSpinBox *m_address = nullptr;
    QLineEdit *m_alias = nullptr;
    QCheckBox *m_readOnly = nullptr;
    QComboBox *m_function = nullptr;
    QComboBox *m_type = nullptr;
    QCheckBox *m_addFurther = nullptr;
};
