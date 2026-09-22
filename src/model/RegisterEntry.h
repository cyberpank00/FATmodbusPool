#pragma once

#include <QMetaType>
#include <QString>

// Modbus function used to poll a register.
enum class ModbusFunction {
    ReadCoils = 1,            // FC01
    ReadDiscreteInputs = 2,   // FC02
    ReadHoldingRegisters = 3, // FC03
    ReadInputRegisters = 4,   // FC04
};

// How the raw register(s) should be interpreted. Word order is encoded in the
// type (matching the reference "Add register" dialog).
enum class DataType {
    CoilBit,        // Coil/Discrete input (single bit)
    U16,            // 16 bit unsigned
    S16,            // 16 bit signed
    U32_ABCD,       // 32 bit unsigned (AB CD)
    U32_CDAB,       // 32 bit unsigned - word swap (CD AB)
    S32_ABCD,       // 32 bit signed (AB CD)
    S32_CDAB,       // 32 bit signed - word swap (CD AB)
    F32_ABCD,       // 32 bit float (AB CD)
    F32_CDAB,       // 32 bit float - word swap (CD AB)
    U64_ABCDEFGH,   // 64 bit unsigned (AB CD EF GH)
    U64_REV,        // 64 bit unsigned - word reverse (GH EF CD AB)
    S64_ABCDEFGH,   // 64 bit signed (AB CD EF GH)
    S64_REV,        // 64 bit signed - word reverse (GH EF CD AB)
    D64_ABCDEFGH,   // 64 bit double (AB CD EF GH)
    D64_REV,        // 64 bit double - word reverse (GH EF CD AB)
};

// Number base used to display (and enter) the value.
enum class Radix {
    Dec,
    Hex,
    Oct,
    Bin,
};

struct RegisterEntry {
    int address = 0;
    QString alias;
    bool readOnly = true;
    ModbusFunction function = ModbusFunction::ReadCoils;
    DataType type = DataType::U16;
    Radix radix = Radix::Dec;
    double multiplier = 1.0;
    double offset = 0.0;
    int decimals = 0;

    // Runtime state (not persisted).
    QString currentValue;   // formatted display string
    bool valueValid = false;

    // Number of 16-bit registers this entry occupies.
    int registerCount() const {
        switch (type) {
        case DataType::CoilBit:
            return 1;
        case DataType::U16:
        case DataType::S16:
            return 1;
        case DataType::U64_ABCDEFGH:
        case DataType::U64_REV:
        case DataType::S64_ABCDEFGH:
        case DataType::S64_REV:
        case DataType::D64_ABCDEFGH:
        case DataType::D64_REV:
            return 4;
        default:
            return 2; // all 32-bit variants
        }
    }

    // True when the value is read as a single bit (via FC01/FC02).
    bool isBitFunction() const {
        return function == ModbusFunction::ReadCoils
            || function == ModbusFunction::ReadDiscreteInputs;
    }

    // Width of the value in bits (16 * registerCount, or 1 for a coil).
    int bitWidth() const { return type == DataType::CoilBit ? 1 : 16 * registerCount(); }

    bool isFloatType() const {
        return type == DataType::F32_ABCD || type == DataType::F32_CDAB
            || type == DataType::D64_ABCDEFGH || type == DataType::D64_REV;
    }
};

QString functionToString(ModbusFunction fn);
QString dataTypeToString(DataType type);
QString radixToString(Radix radix);
ModbusFunction functionFromString(const QString &s, bool *ok = nullptr);
DataType dataTypeFromString(const QString &s, bool *ok = nullptr);
Radix radixFromString(const QString &s, bool *ok = nullptr);

// Ordered lists (for populating combo boxes).
const QList<DataType> &allDataTypes();
const QList<ModbusFunction> &allFunctions();
const QList<Radix> &allRadixes();

Q_DECLARE_METATYPE(RegisterEntry)
