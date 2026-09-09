#pragma once

#include <QMainWindow>
#include <QVector>

#include "model/RegisterEntry.h"
#include "modbus/ModbusClient.h"

class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTableView;
class QThread;
class QTimer;
class QToolButton;

class RegisterTableModel;
class PollingWorker;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

signals:
    void requestStart(const ConnectionParams &params, const QVector<RegisterEntry> &registers);
    void requestStop();
    void requestUpdateRegisters(const QVector<RegisterEntry> &registers);
    void requestWrite(int row, const QString &text);

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onConnectClicked();
    void onAddRegister();
    void onEditRegister(const QModelIndex &index);
    void onTableContextMenu(const QPoint &pos);
    void deleteSelectedRows();
    void onModeTcp();
    void onModeSerial();

    void newConfig();
    void openConfig();
    bool saveConfig();
    bool saveConfigAs();
    void showAbout();
    void refreshSerialPorts();

    // From worker (queued):
    void onConnected();
    void onDisconnected(const QString &reason);
    void onReconnecting(const QString &reason);
    void onPortStatusChanged(bool open, const QString &info);
    void onDeviceStatusChanged(bool responding);
    void onPollStats(qint64 elapsedMs);
    void onStatusMessage(const QString &message);
    void onValueUpdated(int row, const QString &value, bool valid);
    void onWriteFinished(int row, bool ok, const QString &error);

private:
    void buildToolbar();
    void buildConnectionPanel(QWidget *parent);
    void buildTable(QWidget *parent);
    void setupWorker();
    void setConnectedState(bool connected);
    ConnectionParams gatherParams() const;
    void applyParams(const ConnectionParams &params);
    void setStatus(const QString &text, bool connected);

    RegisterTableModel *m_model = nullptr;
    QTableView *m_table = nullptr;

    QThread *m_thread = nullptr;
    PollingWorker *m_worker = nullptr;

    // Connection controls
    QPushButton *m_connectButton = nullptr;
    QPushButton *m_addRegisterButton = nullptr;
    QToolButton *m_tcpButton = nullptr;
    QToolButton *m_serialButton = nullptr;
    QStackedWidget *m_modeStack = nullptr;

    QSpinBox *m_slaveId = nullptr;
    QSpinBox *m_timeout = nullptr;
    QSpinBox *m_pollFreq = nullptr;

    // TCP page
    QLineEdit *m_host = nullptr;
    QSpinBox *m_port = nullptr;

    // Serial page
    QComboBox *m_serialPort = nullptr;
    QComboBox *m_baud = nullptr;
    QComboBox *m_dataBits = nullptr;
    QComboBox *m_parity = nullptr;
    QComboBox *m_stopBits = nullptr;

    QLabel *m_portStatus = nullptr;
    QLineEdit *m_statusLine = nullptr;
    QLabel *m_pollStatsLabel = nullptr;
    QTimer *m_portRefreshTimer = nullptr;

    QString m_currentFile;
    QString m_pendingDisconnectReason;
    bool m_connected = false;
};
