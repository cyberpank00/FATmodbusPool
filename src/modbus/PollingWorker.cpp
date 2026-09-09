#include "modbus/PollingWorker.h"

#include <QElapsedTimer>
#include <QTimer>

#include <cstring>

PollingWorker::PollingWorker(QObject *parent)
    : QObject(parent)
{
}

PollingWorker::~PollingWorker()
{
    m_client.disconnect();
}

void PollingWorker::start(const ConnectionParams &params, const QVector<RegisterEntry> &registers)
{
    m_abort = false;
    m_params = params;
    m_registers = registers;

    QString err;
    if (!m_client.connectDevice(params, &err)) {
        emit disconnected(err);
        return;
    }

    m_running = true;
    m_deviceResponding = -1;
    emit connected();

    const QString info = targetInfo();
    emit portStatusChanged(true, info);
    emit statusMessage(QStringLiteral("Port opened: %1").arg(info));

    if (!m_timer) {
        m_timer = new QTimer(this);
        connect(m_timer, &QTimer::timeout, this, &PollingWorker::poll);
    }
    if (!m_reconnectTimer) {
        m_reconnectTimer = new QTimer(this);
        connect(m_reconnectTimer, &QTimer::timeout, this, &PollingWorker::tryReconnect);
    }
    m_timer->setInterval(qMax(50, params.pollIntervalMs));
    m_timer->start();

    // Immediate first poll.
    poll();
}

QString PollingWorker::targetInfo() const
{
    return m_params.useTcp
        ? QStringLiteral("TCP %1:%2").arg(m_params.host).arg(m_params.port)
        : m_params.serialPort;
}

void PollingWorker::stop()
{
    m_abort = false;
    m_running = false;
    m_deviceResponding = -1;
    if (m_timer)
        m_timer->stop();
    if (m_reconnectTimer)
        m_reconnectTimer->stop();
    m_client.disconnect();
    emit deviceStatusChanged(false);
    emit portStatusChanged(false, QString());
    emit disconnected(QStringLiteral("NOT CONNECTED"));
}

void PollingWorker::updateRegisters(const QVector<RegisterEntry> &registers)
{
    // Runs between poll cycles (queued slot), so the swap is safe.
    m_registers = registers;
}

void PollingWorker::handleLinkLost(const QString &detail)
{
    // The session stays active (m_running): close the broken transport and
    // keep trying to re-establish it until it works or the user disconnects.
    m_deviceResponding = -1;
    if (m_timer)
        m_timer->stop();
    m_client.disconnect();
    emit deviceStatusChanged(false);
    emit portStatusChanged(false, QString());
    emit statusMessage(QStringLiteral("Connection lost: %1 — reconnecting").arg(detail));
    emit reconnecting(detail);

    m_reconnectTimer->setInterval(qMax(500, m_params.pollIntervalMs));
    m_reconnectTimer->start();
}

void PollingWorker::tryReconnect()
{
    if (!m_running || m_abort) {
        m_reconnectTimer->stop();
        return;
    }

    QString err;
    if (!m_client.connectDevice(m_params, &err)) {
        emit statusMessage(QStringLiteral("Reconnect failed: %1").arg(err));
        return; // timer keeps firing
    }

    m_reconnectTimer->stop();
    m_deviceResponding = -1;
    emit connected();
    emit portStatusChanged(true, targetInfo());
    emit statusMessage(QStringLiteral("Reconnected: %1").arg(targetInfo()));
    m_timer->start();
    poll();
}

void PollingWorker::poll()
{
    if (!m_running || !m_client.isConnected())
        return;

    QElapsedTimer pollTimer;
    pollTimer.start();

    int okCount = 0;
    int failCount = 0;

    for (int row = 0; row < m_registers.size(); ++row) {
        // React to Disconnect immediately instead of waiting out the
        // timeouts of all remaining registers.
        if (m_abort)
            return;

        const RegisterEntry &e = m_registers.at(row);
        QString err;
        bool ok = false;

        if (e.isBitFunction()) {
            QVector<quint8> bits;
            if (m_client.readBits(e.function, e.address, 1, bits, &err) && !bits.isEmpty()) {
                emit valueUpdated(row, bits.at(0) ? QStringLiteral("1") : QStringLiteral("0"), true);
                ok = true;
            } else {
                emit valueUpdated(row, QString(), false);
                emit statusMessage(QStringLiteral("Read error @%1: %2").arg(e.address).arg(err));
            }
        } else {
            QVector<quint16> regs;
            if (m_client.readRegisters(e.function, e.address, e.registerCount(), regs, &err)) {
                emit valueUpdated(row, formatValue(e, regs), true);
                ok = true;
            } else {
                emit valueUpdated(row, QString(), false);
                emit statusMessage(QStringLiteral("Read error @%1: %2").arg(e.address).arg(err));
            }
        }

        // A broken TCP transport (e.g. the device accepts only one client and
        // closed our socket) is not "no response" — the link itself is gone.
        if (!ok && m_params.useTcp
            && m_client.lastErrorKind() == ModbusClient::ErrorKind::Link) {
            handleLinkLost(err);
            return;
        }

        ok ? ++okCount : ++failCount;
    }

    // Device is considered "connected" when it replies to at least one request.
    const int responding = (okCount > 0) ? 1 : 0;
    if (responding != m_deviceResponding) {
        m_deviceResponding = responding;
        emit deviceStatusChanged(responding == 1);
    }

    emit pollStats(pollTimer.elapsed());
}

namespace {
// Combine `count` 16-bit registers into a 64-bit word. When `reverse` is set the
// register order is reversed (word swap / word reverse).
quint64 assembleWord(const QVector<quint16> &regs, int count, bool reverse)
{
    quint64 v = 0;
    if (!reverse) {
        for (int i = 0; i < count; ++i)
            v = (v << 16) | regs.value(i);
    } else {
        for (int i = count - 1; i >= 0; --i)
            v = (v << 16) | regs.value(i);
    }
    return v;
}
}

QString PollingWorker::formatValue(const RegisterEntry &e, const QVector<quint16> &regs) const
{
    double raw = 0.0;

    switch (e.type) {
    case DataType::CoilBit:
        raw = regs.value(0) ? 1.0 : 0.0;
        break;
    case DataType::U16:
        raw = static_cast<double>(regs.value(0));
        break;
    case DataType::S16:
        raw = static_cast<double>(static_cast<qint16>(regs.value(0)));
        break;
    case DataType::U32_ABCD:
    case DataType::U32_CDAB: {
        const quint32 u = static_cast<quint32>(assembleWord(regs, 2, e.type == DataType::U32_CDAB));
        raw = static_cast<double>(u);
        break;
    }
    case DataType::S32_ABCD:
    case DataType::S32_CDAB: {
        const quint32 u = static_cast<quint32>(assembleWord(regs, 2, e.type == DataType::S32_CDAB));
        raw = static_cast<double>(static_cast<qint32>(u));
        break;
    }
    case DataType::F32_ABCD:
    case DataType::F32_CDAB: {
        const quint32 u = static_cast<quint32>(assembleWord(regs, 2, e.type == DataType::F32_CDAB));
        float f;
        std::memcpy(&f, &u, sizeof(f));
        raw = static_cast<double>(f);
        break;
    }
    case DataType::U64_ABCDEFGH:
    case DataType::U64_REV: {
        const quint64 u = assembleWord(regs, 4, e.type == DataType::U64_REV);
        raw = static_cast<double>(u);
        break;
    }
    case DataType::S64_ABCDEFGH:
    case DataType::S64_REV: {
        const quint64 u = assembleWord(regs, 4, e.type == DataType::S64_REV);
        raw = static_cast<double>(static_cast<qint64>(u));
        break;
    }
    case DataType::D64_ABCDEFGH:
    case DataType::D64_REV: {
        const quint64 u = assembleWord(regs, 4, e.type == DataType::D64_REV);
        double d;
        std::memcpy(&d, &u, sizeof(d));
        raw = d;
        break;
    }
    }

    const double scaled = raw * e.multiplier + e.offset;
    return QString::number(scaled, 'f', qMax(0, e.decimals));
}

void PollingWorker::writeValue(int row, const QString &text)
{
    if (row < 0 || row >= m_registers.size()) {
        emit writeFinished(row, false, QStringLiteral("Invalid row"));
        return;
    }
    const RegisterEntry &e = m_registers.at(row);
    QString err;

    if (e.isBitFunction()) {
        const bool on = (text.trimmed() != QStringLiteral("0")) &&
                        (text.compare(QStringLiteral("false"), Qt::CaseInsensitive) != 0) &&
                        !text.trimmed().isEmpty();
        const bool ok = m_client.writeCoil(e.address, on, &err);
        emit writeFinished(row, ok, err);
        return;
    }

    // For holding registers: reverse scaling, then write raw 16-bit value.
    bool numOk = false;
    const double scaled = text.toDouble(&numOk);
    if (!numOk) {
        emit writeFinished(row, false, QStringLiteral("Not a number"));
        return;
    }
    const double rawd = e.multiplier != 0.0 ? (scaled - e.offset) / e.multiplier : 0.0;
    const quint16 raw = static_cast<quint16>(qRound(rawd));
    const bool ok = m_client.writeRegister(e.address, raw, &err);
    emit writeFinished(row, ok, err);
}
