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
        tr("Добавить ещё несколько регистров того же типа.\n"
           "Адреса будут идти подряд, поля Alias останутся пустыми."),
        this);

    m_furtherCount = new QSpinBox(this);
    m_furtherCount->setRange(1, 1000);
    m_furtherCount->setValue(1);
    m_furtherCount->setEnabled(false);
    m_furtherCount->setFixedWidth(60);
    connect(m_addFurther, &QCheckBox::toggled, m_furtherCount, &QWidget::setEnabled);

    auto *furtherRow = new QHBoxLayout;
    furtherRow->addWidget(m_addFurther, 1);
    furtherRow->addWidget(m_furtherCount, 0, Qt::AlignTop);

    auto *form = new QFormLayout;
    form->addRow(tr("Address"), m_address);
    form->addRow(tr("Alias"), m_alias);
    form->addRow(QString(), m_readOnly);
    form->addRow(tr("Read function"), m_function);
    form->addRow(tr("Type"), m_type);
    form->addRow(furtherRow);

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

int AddRegisterDialog::furtherCount() const
{
    return m_addFurther->isChecked() ? m_furtherCount->value() : 0;
}

void AddRegisterDialog::setAddFurtherVisible(bool visible)
{
    m_addFurther->setVisible(visible);
    m_furtherCount->setVisible(visible);
}
