#pragma once

#include <QObject>
#include <QVector>

#include <atomic>

#include "model/RegisterEntry.h"
#include "modbus/ModbusClient.h"

class QTimer;

// Runs the Modbus polling loop in its own thread. Owns a ModbusClient.
class PollingWorker : public QObject {
    Q_OBJECT
public:
    explicit PollingWorker(QObject *parent = nullptr);
    ~PollingWorker() override;

    // Thread-safe: request the current poll cycle to stop as soon as possible.
    // Called directly from the GUI thread because the queued stop() slot can't
    // run while the worker is busy waiting for register timeouts in poll().
    void abort() { m_abort = true; }

public slots:
    // Connect and start polling the given registers.
    void start(const ConnectionParams &params, const QVector<RegisterEntry> &registers);
    // Stop polling and disconnect.
    void stop();
    // Replace the polled register set without reconnecting (applies inline
    // edits such as multiplier/offset/decimals/type immediately).
    void updateRegisters(const QVector<RegisterEntry> &registers);
    // Write a value to a (non read-only) register identified by its row.
    void writeValue(int row, const QString &text);

signals:
    void connected();
    void disconnected(const QString &reason);
    // An established link was lost; the worker keeps trying to reconnect
    // until it succeeds or stop() is called.
    void reconnecting(const QString &reason);
    // Serial/TCP link opened or closed (info describes the target).
    void portStatusChanged(bool open, const QString &info);
    // Whether the device is actually replying to polls.
    void deviceStatusChanged(bool responding);
    void statusMessage(const QString &message);
    void valueUpdated(int row, const QString &value, bool valid);
    void writeFinished(int row, bool ok, const QString &error);
    // Duration of the last completed poll cycle, in milliseconds.
    void pollStats(qint64 elapsedMs);

private slots:
    void poll();
    void tryReconnect();

private:
    QString formatValue(const RegisterEntry &e, const QVector<quint16> &regs) const;
    // Transport broke (socket closed by peer, etc.): close and start
    // reconnect attempts.
    void handleLinkLost(const QString &detail);
    QString targetInfo() const;

    ModbusClient m_client;
    ConnectionParams m_params;
    QVector<RegisterEntry> m_registers;
    QTimer *m_timer = nullptr;
    QTimer *m_reconnectTimer = nullptr;
    bool m_running = false;
    int m_deviceResponding = -1; // -1 unknown, 0 no, 1 yes
    std::atomic_bool m_abort{false};
};
