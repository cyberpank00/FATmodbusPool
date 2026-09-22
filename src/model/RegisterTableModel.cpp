#include "model/RegisterTableModel.h"

#include <QColor>
#include <QFont>
#include <QList>

QString functionToString(ModbusFunction fn)
{
    switch (fn) {
    case ModbusFunction::ReadCoils: return QStringLiteral("Read Coil (01)");
    case ModbusFunction::ReadDiscreteInputs: return QStringLiteral("Read Discrete Input (02)");
    case ModbusFunction::ReadHoldingRegisters: return QStringLiteral("Read Holding Registers (03)");
    case ModbusFunction::ReadInputRegisters: return QStringLiteral("Read Input Registers (04)");
    }
    return QString();
}

QString dataTypeToString(DataType type)
{
    switch (type) {
    case DataType::CoilBit: return QStringLiteral("Coil/Discrete input");
    case DataType::U16: return QStringLiteral("16 bit unsigned");
    case DataType::S16: return QStringLiteral("16 bit signed");
    case DataType::U32_ABCD: return QStringLiteral("32 bit unsigned (AB CD)");
    case DataType::U32_CDAB: return QStringLiteral("32 bit unsigned - word swap (CD AB)");
    case DataType::S32_ABCD: return QStringLiteral("32 bit signed (AB CD)");
    case DataType::S32_CDAB: return QStringLiteral("32 bit signed - word swap (CD AB)");
    case DataType::F32_ABCD: return QStringLiteral("32 bit float (AB CD)");
    case DataType::F32_CDAB: return QStringLiteral("32 bit float - word swap (CD AB)");
    case DataType::U64_ABCDEFGH: return QStringLiteral("64 bit unsigned (AB CD EF GH)");
    case DataType::U64_REV: return QStringLiteral("64 bit unsigned - word reverse (GH EF CD AB)");
    case DataType::S64_ABCDEFGH: return QStringLiteral("64 bit signed (AB CD EF GH)");
    case DataType::S64_REV: return QStringLiteral("64 bit signed - word reverse (GH EF CD AB)");
    case DataType::D64_ABCDEFGH: return QStringLiteral("64 bit double (AB CD EF GH)");
    case DataType::D64_REV: return QStringLiteral("64 bit double - word reverse (GH EF CD AB)");
    }
    return QString();
}

QString radixToString(Radix radix)
{
    switch (radix) {
    case Radix::Dec: return QStringLiteral("DEC");
    case Radix::Hex: return QStringLiteral("HEX");
    case Radix::Oct: return QStringLiteral("OCT");
    case Radix::Bin: return QStringLiteral("BIN");
    }
    return QString();
}

const QList<Radix> &allRadixes()
{
    static const QList<Radix> radixes = {Radix::Dec, Radix::Hex, Radix::Oct, Radix::Bin};
    return radixes;
}

Radix radixFromString(const QString &s, bool *ok)
{
    const QString t = s.trimmed();
    for (Radix r : allRadixes()) {
        if (radixToString(r).compare(t, Qt::CaseInsensitive) == 0) {
            if (ok) *ok = true;
            return r;
        }
    }
    if (ok) *ok = false;
    return Radix::Dec;
}

const QList<ModbusFunction> &allFunctions()
{
    static const QList<ModbusFunction> fns = {
        ModbusFunction::ReadCoils,
        ModbusFunction::ReadDiscreteInputs,
        ModbusFunction::ReadHoldingRegisters,
        ModbusFunction::ReadInputRegisters,
    };
    return fns;
}

const QList<DataType> &allDataTypes()
{
    static const QList<DataType> types = {
        DataType::CoilBit,
        DataType::U16,
        DataType::S16,
        DataType::U32_ABCD,
        DataType::U32_CDAB,
        DataType::S32_ABCD,
        DataType::S32_CDAB,
        DataType::F32_ABCD,
        DataType::F32_CDAB,
        DataType::U64_ABCDEFGH,
        DataType::U64_REV,
        DataType::S64_ABCDEFGH,
        DataType::S64_REV,
        DataType::D64_ABCDEFGH,
        DataType::D64_REV,
    };
    return types;
}

ModbusFunction functionFromString(const QString &s, bool *ok)
{
    for (ModbusFunction fn : allFunctions()) {
        if (functionToString(fn) == s) {
            if (ok) *ok = true;
            return fn;
        }
    }
    if (ok) *ok = false;
    return ModbusFunction::ReadCoils;
}

DataType dataTypeFromString(const QString &s, bool *ok)
{
    const QString t = s.trimmed();
    for (DataType dt : allDataTypes()) {
        if (dataTypeToString(dt) == t) {
            if (ok) *ok = true;
            return dt;
        }
    }
    if (ok) *ok = false;
    return DataType::U16;
}

RegisterTableModel::RegisterTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int RegisterTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_entries.size();
}

int RegisterTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant RegisterTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_entries.size())
        return QVariant();

    const RegisterEntry &e = m_entries.at(index.row());

    if (role == Qt::DisplayRole || role == Qt::EditRole) {
        switch (index.column()) {
        case ColAddress: return e.address;
        case ColAlias: return e.alias;
        case ColCurrentValue: return e.valueValid ? e.currentValue : QStringLiteral("—");
        case ColReadOnly: return QVariant(); // shown via checkbox
        case ColFunction: return functionToString(e.function);
        case ColType: return dataTypeToString(e.type);
        case ColFormat: return radixToString(e.radix);
        case ColMultiplier: return e.multiplier;
        case ColOffset: return e.offset;
        case ColDecimals: return e.decimals;
        }
    }

    if (role == Qt::CheckStateRole && index.column() == ColReadOnly)
        return e.readOnly ? Qt::Checked : Qt::Unchecked;

    if (role == Qt::TextAlignmentRole) {
        switch (index.column()) {
        case ColAddress:
        case ColCurrentValue:
        case ColMultiplier:
        case ColOffset:
        case ColDecimals:
            return int(Qt::AlignRight | Qt::AlignVCenter);
        case ColReadOnly:
            return int(Qt::AlignCenter);
        default:
            return int(Qt::AlignLeft | Qt::AlignVCenter);
        }
    }

    if (role == Qt::ForegroundRole && index.column() == ColCurrentValue && !e.valueValid)
        return QColor(Qt::gray);

    return QVariant();
}

QVariant RegisterTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole)
        return QVariant();
    if (orientation == Qt::Vertical)
        return section + 1;

    switch (section) {
    case ColAddress: return QStringLiteral("Address");
    case ColAlias: return QStringLiteral("Alias");
    case ColCurrentValue: return QStringLiteral("Current value");
    case ColReadOnly: return QStringLiteral("ReadOnly");
    case ColFunction: return QStringLiteral("Function");
    case ColType: return QStringLiteral("Type");
    case ColFormat: return QStringLiteral("Format");
    case ColMultiplier: return QStringLiteral("Multiplier");
    case ColOffset: return QStringLiteral("Offset");
    case ColDecimals: return QStringLiteral("Decimal places");
    }
    return QVariant();
}

Qt::ItemFlags RegisterTableModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;

    Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable;

    switch (index.column()) {
    case ColReadOnly:
        // Not selectable: prevents the style from drawing the selection
        // accent (blue bar) in the check box cell.
        f = Qt::ItemIsEnabled | Qt::ItemIsUserCheckable;
        break;
    case ColCurrentValue:
        // Editable when not read-only. The write uses FC05 for bit functions
        // and FC06 for register functions; many devices accept writes to the
        // same addresses they expose as input registers, so the function is
        // not restricted here — the device decides.
        if (!m_entries.at(index.row()).readOnly)
            f |= Qt::ItemIsEditable;
        break;
    default:
        f |= Qt::ItemIsEditable;
        break;
    }
    return f;
}

bool RegisterTableModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_entries.size())
        return false;

    RegisterEntry &e = m_entries[index.row()];

    if (role == Qt::CheckStateRole && index.column() == ColReadOnly) {
        e.readOnly = value.toInt() == Qt::Checked;
        emit dataChanged(index, index, {Qt::CheckStateRole});
        return true;
    }

    if (role != Qt::EditRole)
        return false;

    bool ok = false;
    switch (index.column()) {
    case ColCurrentValue:
        // The value is not stored locally: request a Modbus write; the next
        // poll cycle will refresh the displayed value from the device.
        emit writeRequested(index.row(), value.toString());
        return true;
    case ColAddress: {
        const int v = value.toInt(&ok);
        if (!ok) return false;
        e.address = v;
        break;
    }
    case ColAlias:
        e.alias = value.toString();
        break;
    case ColFunction:
        e.function = functionFromString(value.toString());
        break;
    case ColType:
        e.type = dataTypeFromString(value.toString());
        break;
    case ColFormat:
        e.radix = radixFromString(value.toString());
        break;
    case ColMultiplier: {
        const double v = value.toDouble(&ok);
        if (!ok) return false;
        e.multiplier = v;
        break;
    }
    case ColOffset: {
        const double v = value.toDouble(&ok);
        if (!ok) return false;
        e.offset = v;
        break;
    }
    case ColDecimals: {
        const int v = value.toInt(&ok);
        if (!ok || v < 0) return false;
        e.decimals = v;
        break;
    }
    default:
        return false;
    }

    emit dataChanged(index, index, {Qt::DisplayRole, Qt::EditRole});
    return true;
}

void RegisterTableModel::addRegister(const RegisterEntry &entry)
{
    beginInsertRows(QModelIndex(), m_entries.size(), m_entries.size());
    m_entries.append(entry);
    endInsertRows();
}

void RegisterTableModel::removeRows(int row, int count)
{
    if (row < 0 || count <= 0 || row + count > m_entries.size())
        return;
    beginRemoveRows(QModelIndex(), row, row + count - 1);
    m_entries.remove(row, count);
    endRemoveRows();
}

void RegisterTableModel::clear()
{
    if (m_entries.isEmpty())
        return;
    beginResetModel();
    m_entries.clear();
    endResetModel();
}

void RegisterTableModel::setRegisters(const QVector<RegisterEntry> &entries)
{
    beginResetModel();
    m_entries = entries;
    endResetModel();
}

void RegisterTableModel::updateValue(int row, const QString &value, bool valid)
{
    if (row < 0 || row >= m_entries.size())
        return;
    m_entries[row].currentValue = value;
    m_entries[row].valueValid = valid;
    const QModelIndex idx = index(row, ColCurrentValue);
    emit dataChanged(idx, idx, {Qt::DisplayRole, Qt::ForegroundRole});
}
