#include "ui/AddRegisterDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStyle>
#include <QVBoxLayout>

#include "model/RegisterTableModel.h"

AddRegisterDialog::AddRegisterDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Add register"));

    m_address = new QSpinBox(this);
    m_address->setRange(0, 65535);

    m_alias = new QLineEdit(this);

    m_readOnly = new QCheckBox(tr("Read only (prevents the register value to be edited)"), this);
    m_readOnly->setChecked(true);

    m_function = new QComboBox(this);
    for (ModbusFunction fn : allFunctions())
        m_function->addItem(functionToString(fn), int(fn));
    m_function->setCurrentText(functionToString(ModbusFunction::ReadCoils));

    m_type = new QComboBox(this);
    for (DataType t : allDataTypes())
        m_type->addItem(dataTypeToString(t), int(t));
    m_type->setCurrentText(dataTypeToString(DataType::CoilBit));

    m_addFurther = new QCheckBox(
        tr("Add further registers of the same kind. Addresses will be\n"
           "consecutive and aliases will be empty."),
        this);

    auto *form = new QFormLayout;
    form->addRow(tr("Address"), m_address);
    form->addRow(tr("Alias"), m_alias);
    form->addRow(QString(), m_readOnly);
    form->addRow(tr("Read function"), m_function);
    form->addRow(tr("Type"), m_type);
    form->addRow(QString(), m_addFurther);

    auto *buttons = new QDialogButtonBox(this);
    QPushButton *ok = buttons->addButton(tr("Ok"), QDialogButtonBox::AcceptRole);
    ok->setIcon(style()->standardIcon(QStyle::SP_DialogOkButton));
    QPushButton *cancel = buttons->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
    cancel->setIcon(style()->standardIcon(QStyle::SP_DialogCancelButton));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addStretch();
    layout->addWidget(buttons);

    setMinimumWidth(440);
}

void AddRegisterDialog::setEntry(const RegisterEntry &e)
{
    m_address->setValue(e.address);
    m_alias->setText(e.alias);
    m_readOnly->setChecked(e.readOnly);
    m_function->setCurrentText(functionToString(e.function));
    m_type->setCurrentText(dataTypeToString(e.type));
}

RegisterEntry AddRegisterDialog::entry() const
{
    RegisterEntry e;
    e.address = m_address->value();
    e.alias = m_alias->text();
    e.readOnly = m_readOnly->isChecked();
    e.function = static_cast<ModbusFunction>(m_function->currentData().toInt());
    e.type = static_cast<DataType>(m_type->currentData().toInt());
    return e;
}

bool AddRegisterDialog::addFurther() const
{
    return m_addFurther->isChecked();
}

void AddRegisterDialog::prepareNext()
{
    const RegisterEntry prev = entry();
    m_address->setValue(prev.address + prev.registerCount());
    m_alias->clear();
}

void AddRegisterDialog::setAddFurtherVisible(bool visible)
{
    m_addFurther->setVisible(visible);
}
