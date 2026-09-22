#pragma once

#include <QAbstractTableModel>
#include <QVector>

#include "model/RegisterEntry.h"

class RegisterTableModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column {
        ColAddress = 0,
        ColAlias,
        ColCurrentValue,
        ColReadOnly,
        ColFunction,
        ColType,
        ColFormat,
        ColMultiplier,
        ColOffset,
        ColDecimals,
        ColumnCount,
    };

    explicit RegisterTableModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    bool setData(const QModelIndex &index, const QVariant &value,
                 int role = Qt::EditRole) override;

    void addRegister(const RegisterEntry &entry);
    void removeRows(int row, int count);
    void clear();
    void setRegisters(const QVector<RegisterEntry> &entries);

    const QVector<RegisterEntry> &registers() const { return m_entries; }
    RegisterEntry entry(int row) const { return m_entries.value(row); }

    // Update runtime value from the polling worker.
    void updateValue(int row, const QString &value, bool valid);

signals:
    // Emitted when the user edits "Current value" of a writable register;
    // the actual write is performed over Modbus (no local model change).
    void writeRequested(int row, const QString &value);

private:
    QVector<RegisterEntry> m_entries;
};
