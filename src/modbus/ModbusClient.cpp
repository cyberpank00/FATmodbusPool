#include "modbus/ModbusClient.h"

#include <modbus.h>

#include <cerrno>
#include <cstring>

#ifdef _WIN32
#include <winsock2.h>
#endif

namespace {
QString lastError()
{
    return QString::fromLocal8Bit(modbus_strerror(errno));
}
}

ModbusClient::ModbusClient() = default;

ModbusClient::ErrorKind ModbusClient::classifyError() const
{
    const int err = errno;
    if (err == ETIMEDOUT)
        return ErrorKind::Timeout;
    // Modbus exceptions and frame errors (bad CRC, unexpected data, ...) all
    // live above MODBUS_ENOBASE: the device is reachable, it just complained.
    if (err >= MODBUS_ENOBASE)
        return ErrorKind::Protocol;

#ifdef _WIN32
    if (m_useTcp) {
        // Winsock does not set errno; libmodbus only maps recv()==0 to
        // ECONNRESET, so look at the socket error directly.
        switch (WSAGetLastError()) {
        case WSAECONNRESET:
        case WSAECONNABORTED:
        case WSAECONNREFUSED:
        case WSAENOTCONN:
        case WSAENETRESET:
        case WSAENETDOWN:
        case WSAESHUTDOWN:
        case WSAENOTSOCK:
            return ErrorKind::Link;
        default:
            break;
        }
    }
#endif
    switch (err) {
    case ECONNRESET:
    case ECONNABORTED:
    case ENOTCONN:
    case EPIPE:
    case EBADF:
        return ErrorKind::Link;
    default:
        return ErrorKind::Protocol;
    }
}

bool ModbusClient::fail(QString *error)
{
    m_lastErrorKind = classifyError();
    if (error) {
        // Winsock errors are unknown to modbus_strerror() ("Unknown error").
        *error = m_lastErrorKind == ErrorKind::Link
                     ? QStringLiteral("connection closed by device")
                     : lastError();
    }
    return false;
}

ModbusClient::~ModbusClient()
{
    disconnect();
}

bool ModbusClient::connectDevice(const ConnectionParams &params, QString *error)
{
    disconnect();

    if (params.useTcp) {
        m_ctx = modbus_new_tcp(params.host.toLocal8Bit().constData(), params.port);
    } else {
        // libmodbus on Windows accepts "COMx"; for COM10+ the "\\.\COMx" form is needed.
        QString dev = params.serialPort;
        if (dev.startsWith(QStringLiteral("COM"), Qt::CaseInsensitive)) {
            bool ok = false;
            const int num = dev.mid(3).toInt(&ok);
            if (ok && num >= 10)
                dev = QStringLiteral("\\\\.\\") + dev;
        }
        m_ctx = modbus_new_rtu(dev.toLocal8Bit().constData(),
                               params.baud, params.parity,
                               params.dataBits, params.stopBits);
    }

    if (!m_ctx) {
        if (error) *error = QStringLiteral("Failed to create Modbus context: %1").arg(lastError());
        return false;
    }

    m_slaveId = params.slaveId;
    m_useTcp = params.useTcp;
    m_lastErrorKind = ErrorKind::None;
    modbus_set_slave(m_ctx, params.slaveId);

    // Response timeout.
    const uint32_t sec = params.timeoutMs / 1000;
    const uint32_t usec = (params.timeoutMs % 1000) * 1000;
    modbus_set_response_timeout(m_ctx, sec, usec);

    if (modbus_connect(m_ctx) == -1) {
        if (error) *error = QStringLiteral("Connection failed: %1").arg(lastError());
        modbus_free(m_ctx);
        m_ctx = nullptr;
        return false;
    }

#ifdef _WIN32
    if (!params.useTcp) {
        // Workaround for libmodbus on Windows: the RTU backend stores the serial
        // HANDLE in its private data but never sets ctx->s, so the generic
        // _modbus_receive_msg() guard (ctx->s < 0) fails with EINVAL. ctx->s is
        // not used for I/O on Windows RTU, so assigning a valid dummy descriptor
        // (in range [0, FD_SETSIZE)) lets the guard pass without side effects.
        modbus_set_socket(m_ctx, 1);
    }
#endif

    return true;
}

void ModbusClient::disconnect()
{
    if (m_ctx) {
        modbus_close(m_ctx);
        modbus_free(m_ctx);
        m_ctx = nullptr;
    }
}

bool ModbusClient::readRegisters(ModbusFunction fn, int address, int count,
                                 QVector<quint16> &out, QString *error)
{
    if (!m_ctx) {
        if (error) *error = QStringLiteral("Not connected");
        return false;
    }

    // Discard any stale bytes (e.g. a late response to a timed-out request);
    // otherwise it could be mistaken for the answer to this request.
    modbus_flush(m_ctx);

    out.resize(count);
    int rc = -1;
    if (fn == ModbusFunction::ReadInputRegisters)
        rc = modbus_read_input_registers(m_ctx, address, count, out.data());
    else
        rc = modbus_read_registers(m_ctx, address, count, out.data());

    if (rc == -1)
        return fail(error);
    m_lastErrorKind = ErrorKind::None;
    return true;
}

bool ModbusClient::readBits(ModbusFunction fn, int address, int count,
                            QVector<quint8> &out, QString *error)
{
    if (!m_ctx) {
        if (error) *error = QStringLiteral("Not connected");
        return false;
    }

    // See readRegisters: drop stale bytes before issuing a new request.
    modbus_flush(m_ctx);

    out.resize(count);
    int rc = -1;
    if (fn == ModbusFunction::ReadDiscreteInputs)
        rc = modbus_read_input_bits(m_ctx, address, count, out.data());
    else
        rc = modbus_read_bits(m_ctx, address, count, out.data());

    if (rc == -1)
        return fail(error);
    m_lastErrorKind = ErrorKind::None;
    return true;
}

bool ModbusClient::writeRegister(int address, quint16 value, QString *error)
{
    if (!m_ctx) {
        if (error) *error = QStringLiteral("Not connected");
        return false;
    }
    modbus_flush(m_ctx);
    if (modbus_write_register(m_ctx, address, value) == -1)
        return fail(error);
    m_lastErrorKind = ErrorKind::None;
    return true;
}

bool ModbusClient::writeCoil(int address, bool value, QString *error)
{
    if (!m_ctx) {
        if (error) *error = QStringLiteral("Not connected");
        return false;
    }
    modbus_flush(m_ctx);
    if (modbus_write_bit(m_ctx, address, value ? TRUE : FALSE) == -1)
        return fail(error);
    m_lastErrorKind = ErrorKind::None;
    return true;
}
