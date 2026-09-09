#pragma once

#include <QMetaType>
#include <QString>
#include <QVector>

#include "model/RegisterEntry.h"

struct ConnectionParams {
    bool useTcp = true;

    // Common
    int slaveId = 1;
    int timeoutMs = 1000;
    int pollIntervalMs = 1000;

    // TCP
    QString host = QStringLiteral("192.168.0.1");
    int port = 502;

    // Serial (RTU)
    QString serialPort = QStringLiteral("COM1");
    int baud = 9600;
    int dataBits = 8;
    char parity = 'N'; // 'N', 'E', 'O'
    int stopBits = 1;
};

Q_DECLARE_METATYPE(ConnectionParams)

// Opaque libmodbus context (matches typedef in <modbus.h>).
typedef struct _modbus modbus_t;

class ModbusClient {
public:
    // Classification of the last failed operation.
    enum class ErrorKind {
        None,     // last operation succeeded
        Timeout,  // no reply from the device (link is fine)
        Protocol, // device replied with an exception / malformed frame
        Link,     // transport is broken (socket closed/reset, bad handle)
    };

    ModbusClient();
    ~ModbusClient();

    ModbusClient(const ModbusClient &) = delete;
    ModbusClient &operator=(const ModbusClient &) = delete;

    bool connectDevice(const ConnectionParams &params, QString *error = nullptr);
    void disconnect();
    bool isConnected() const { return m_ctx != nullptr; }

    // Read `count` 16-bit registers using FC03/FC04 starting at `address`.
    bool readRegisters(ModbusFunction fn, int address, int count,
                       QVector<quint16> &out, QString *error = nullptr);

    // Read `count` bits using FC01/FC02 starting at `address`.
    bool readBits(ModbusFunction fn, int address, int count,
                  QVector<quint8> &out, QString *error = nullptr);

    // Writes (for non read-only registers).
    bool writeRegister(int address, quint16 value, QString *error = nullptr);
    bool writeCoil(int address, bool value, QString *error = nullptr);

    ErrorKind lastErrorKind() const { return m_lastErrorKind; }

private:
    // Inspect errno / WSAGetLastError() right after a failed libmodbus call.
    ErrorKind classifyError() const;
    bool fail(QString *error);

    modbus_t *m_ctx = nullptr;
    int m_slaveId = 1;
    bool m_useTcp = true;
    ErrorKind m_lastErrorKind = ErrorKind::None;
};
