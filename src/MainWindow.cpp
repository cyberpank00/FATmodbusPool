#include "MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTableView>
#include <QThread>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#include <windows.h>

#include "config/ConfigSerializer.h"
#include "model/RegisterTableModel.h"
#include "modbus/PollingWorker.h"
#include "ui/AddRegisterDialog.h"
#include "ui/CheckBoxDelegate.h"
#include "ui/ComboBoxDelegate.h"

namespace {
QStringList availableSerialPorts()
{
    QStringList ports;
    // Read HKLM\HARDWARE\DEVICEMAP\SERIALCOMM directly. QSettings cannot read
    // these values because their names contain backslashes (e.g. "\Device\Serial0").
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\SERIALCOMM",
                      0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        for (DWORD idx = 0;; ++idx) {
            wchar_t name[512];
            wchar_t data[512];
            DWORD nameLen = 512;
            DWORD dataLen = sizeof(data);
            DWORD type = 0;
            const LONG r = RegEnumValueW(hKey, idx, name, &nameLen, nullptr, &type,
                                         reinterpret_cast<LPBYTE>(data), &dataLen);
            if (r == ERROR_NO_MORE_ITEMS)
                break;
            if (r == ERROR_SUCCESS && type == REG_SZ) {
                QString value = QString::fromWCharArray(data, int(dataLen / sizeof(wchar_t)));
                while (value.endsWith(QChar('\0')))
                    value.chop(1);
                if (!value.isEmpty())
                    ports << value;
            }
        }
        RegCloseKey(hKey);
    }
    ports.removeDuplicates();
    // Sort numerically by the COM index (COM2 before COM10).
    std::sort(ports.begin(), ports.end(), [](const QString &a, const QString &b) {
        return a.mid(3).toInt() < b.mid(3).toInt();
    });
    return ports;
}
} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("FAT Modbus Pool"));
    resize(1024, 600);

    m_model = new RegisterTableModel(this);
    // Inline edit of "Current value" issues an immediate Modbus write.
    connect(m_model, &RegisterTableModel::writeRequested, this,
            [this](int row, const QString &text) {
                if (m_connected)
                    emit requestWrite(row, text);
                else
                    statusBar()->showMessage(tr("Not connected: value not written"), 3000);
            });

    auto *central = new QWidget(this);
    auto *outer = new QVBoxLayout(central);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    buildConnectionPanel(central);

    auto *statusRow = new QWidget(central);
    auto *statusLayout = new QHBoxLayout(statusRow);
    statusLayout->setContentsMargins(4, 2, 4, 2);
    statusLayout->setSpacing(10);

    m_portStatus = new QLabel(statusRow);
    m_portStatus->setMinimumWidth(200);

    m_statusLine = new QLineEdit(statusRow);
    m_statusLine->setReadOnly(true);
    m_statusLine->setFrame(false);
    QFont f = m_statusLine->font();
    f.setFamily(QStringLiteral("Consolas"));
    f.setBold(true);
    m_statusLine->setFont(f);
    m_portStatus->setFont(f);

    statusLayout->addWidget(m_portStatus);
    statusLayout->addWidget(m_statusLine, 1);
    outer->addWidget(statusRow);

    // Polling statistics (last cycle execution time).
    m_pollStatsLabel = new QLabel(central);
    m_pollStatsLabel->setFont(f);
    m_pollStatsLabel->setContentsMargins(4, 0, 4, 2);
    outer->addWidget(m_pollStatsLabel);

    buildTable(central);

    setCentralWidget(central);

    buildToolbar();
    setupWorker();
    setConnectedState(false);
    onPortStatusChanged(false, QString());
    setStatus(QStringLiteral("NOT CONNECTED"), false);

    // Populate COM ports now and keep the list fresh (hot-plug support).
    refreshSerialPorts();
    m_portRefreshTimer = new QTimer(this);
    m_portRefreshTimer->setInterval(3000);
    connect(m_portRefreshTimer, &QTimer::timeout, this, &MainWindow::refreshSerialPorts);
    m_portRefreshTimer->start();
}

MainWindow::~MainWindow()
{
    if (m_thread) {
        m_thread->quit();
        m_thread->wait();
    }
}

void MainWindow::buildToolbar()
{
    auto *tb = addToolBar(QStringLiteral("Main"));
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonIconOnly);
    const QStyle *s = style();

    auto *actNew = tb->addAction(s->standardIcon(QStyle::SP_FileIcon), tr("New"));
    connect(actNew, &QAction::triggered, this, &MainWindow::newConfig);

    auto *actOpen = tb->addAction(s->standardIcon(QStyle::SP_DirOpenIcon), tr("Open"));
    connect(actOpen, &QAction::triggered, this, &MainWindow::openConfig);

    auto *actSave = tb->addAction(s->standardIcon(QStyle::SP_DialogSaveButton), tr("Save"));
    connect(actSave, &QAction::triggered, this, &MainWindow::saveConfig);

    auto *actSaveAs = tb->addAction(s->standardIcon(QStyle::SP_DriveFDIcon), tr("Save As"));
    connect(actSaveAs, &QAction::triggered, this, &MainWindow::saveConfigAs);

    tb->addSeparator();

    auto *actAbout = tb->addAction(s->standardIcon(QStyle::SP_MessageBoxInformation), tr("About"));
    connect(actAbout, &QAction::triggered, this, &MainWindow::showAbout);
}

void MainWindow::buildConnectionPanel(QWidget *parent)
{
    auto *group = new QGroupBox(tr("Modbus connection settings"), parent);
    auto *root = new QHBoxLayout(group);

    // Left column: Connect / Add register
    auto *leftCol = new QVBoxLayout;
    m_connectButton = new QPushButton(tr("Connect"), group);
    m_connectButton->setIcon(style()->standardIcon(QStyle::SP_DialogYesButton));
    connect(m_connectButton, &QPushButton::clicked, this, &MainWindow::onConnectClicked);

    m_addRegisterButton = new QPushButton(tr("Add register"), group);
    m_addRegisterButton->setIcon(style()->standardIcon(QStyle::SP_FileDialogNewFolder));
    connect(m_addRegisterButton, &QPushButton::clicked, this, &MainWindow::onAddRegister);

    leftCol->addWidget(m_connectButton);
    leftCol->addWidget(m_addRegisterButton);
    leftCol->addStretch();
    root->addLayout(leftCol);

    // Mode toggle: TCP/IP vs Serial Port
    auto *modeCol = new QVBoxLayout;
    m_tcpButton = new QToolButton(group);
    m_tcpButton->setText(tr("TCP/IP"));
    m_tcpButton->setCheckable(true);
    m_tcpButton->setChecked(true);
    m_tcpButton->setMinimumSize(64, 40);
    connect(m_tcpButton, &QToolButton::clicked, this, &MainWindow::onModeTcp);

    m_serialButton = new QToolButton(group);
    m_serialButton->setText(tr("Serial\nPort"));
    m_serialButton->setCheckable(true);
    m_serialButton->setMinimumSize(64, 40);
    connect(m_serialButton, &QToolButton::clicked, this, &MainWindow::onModeSerial);

    modeCol->addWidget(m_tcpButton);
    modeCol->addWidget(m_serialButton);
    modeCol->addStretch();
    root->addLayout(modeCol);

    // Right side: common fields + stacked TCP/Serial pages
    auto *rightCol = new QVBoxLayout;

    m_slaveId = new QSpinBox(group);
    m_slaveId->setRange(0, 255);
    m_slaveId->setValue(1);

    m_timeout = new QSpinBox(group);
    m_timeout->setRange(10, 60000);
    m_timeout->setValue(1000);
    m_timeout->setSuffix(QStringLiteral(" ms"));

    m_pollFreq = new QSpinBox(group);
    m_pollFreq->setRange(50, 600000);
    m_pollFreq->setValue(1000);
    m_pollFreq->setSuffix(QStringLiteral(" ms"));

    auto *commonRow = new QHBoxLayout;
    commonRow->addWidget(new QLabel(tr("Modbus slave id"), group));
    commonRow->addWidget(m_slaveId);
    commonRow->addSpacing(12);
    commonRow->addWidget(new QLabel(tr("Timeout (ms)"), group));
    commonRow->addWidget(m_timeout);
    commonRow->addSpacing(12);
    commonRow->addWidget(new QLabel(tr("Polling frequency (ms)"), group));
    commonRow->addWidget(m_pollFreq);
    commonRow->addStretch();
    rightCol->addLayout(commonRow);

    m_modeStack = new QStackedWidget(group);

    // TCP page
    auto *tcpPage = new QWidget(m_modeStack);
    auto *tcpRow = new QHBoxLayout(tcpPage);
    tcpRow->setContentsMargins(0, 0, 0, 0);
    m_host = new QLineEdit(tcpPage);
    m_host->setText(QStringLiteral("192.168.0.1"));
    m_port = new QSpinBox(tcpPage);
    m_port->setRange(1, 65535);
    m_port->setValue(502);
    tcpRow->addWidget(new QLabel(tr("IP Address/name"), tcpPage));
    tcpRow->addWidget(m_host, 1);
    tcpRow->addSpacing(12);
    tcpRow->addWidget(new QLabel(tr("Port"), tcpPage));
    tcpRow->addWidget(m_port);
    m_modeStack->addWidget(tcpPage);

    // Serial page
    auto *serialPage = new QWidget(m_modeStack);
    auto *serialRow = new QHBoxLayout(serialPage);
    serialRow->setContentsMargins(0, 0, 0, 0);

    m_serialPort = new QComboBox(serialPage);
    m_serialPort->setEditable(true);
    m_serialPort->setMinimumWidth(90);

    auto *refreshBtn = new QToolButton(serialPage);
    refreshBtn->setIcon(style()->standardIcon(QStyle::SP_BrowserReload));
    refreshBtn->setToolTip(tr("Refresh available COM ports"));
    connect(refreshBtn, &QToolButton::clicked, this, &MainWindow::refreshSerialPorts);

    m_baud = new QComboBox(serialPage);
    for (int b : {1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200})
        m_baud->addItem(QString::number(b), b);
    m_baud->setCurrentText(QStringLiteral("9600"));

    m_dataBits = new QComboBox(serialPage);
    for (int d : {7, 8})
        m_dataBits->addItem(QString::number(d), d);
    m_dataBits->setCurrentText(QStringLiteral("8"));

    m_parity = new QComboBox(serialPage);
    m_parity->addItem(tr("None"), QChar('N'));
    m_parity->addItem(tr("Even"), QChar('E'));
    m_parity->addItem(tr("Odd"), QChar('O'));

    m_stopBits = new QComboBox(serialPage);
    for (int st : {1, 2})
        m_stopBits->addItem(QString::number(st), st);

    serialRow->addWidget(new QLabel(tr("Port"), serialPage));
    serialRow->addWidget(m_serialPort);
    serialRow->addWidget(refreshBtn);
    serialRow->addSpacing(8);
    serialRow->addWidget(new QLabel(tr("Baud"), serialPage));
    serialRow->addWidget(m_baud);
    serialRow->addSpacing(8);
    serialRow->addWidget(new QLabel(tr("Data"), serialPage));
    serialRow->addWidget(m_dataBits);
    serialRow->addSpacing(8);
    serialRow->addWidget(new QLabel(tr("Parity"), serialPage));
    serialRow->addWidget(m_parity);
    serialRow->addSpacing(8);
    serialRow->addWidget(new QLabel(tr("Stop"), serialPage));
    serialRow->addWidget(m_stopBits);
    serialRow->addStretch();
    m_modeStack->addWidget(serialPage);

    rightCol->addWidget(m_modeStack);
    rightCol->addStretch();
    root->addLayout(rightCol, 1);

    static_cast<QVBoxLayout *>(parent->layout())->addWidget(group);
}

namespace {
// QTableView with access to the (protected) editing state and a fixed
// column-width plan: every column has a minimum width and only the listed
// "stretch" columns grow when the window is enlarged.
class EditAwareTableView : public QTableView {
public:
    using QTableView::QTableView;
    bool isEditing() const { return state() == QAbstractItemView::EditingState; }

    void setColumnPlan(const QVector<int> &minWidths, const QList<int> &stretchColumns)
    {
        m_minWidths = minWidths;
        m_stretchCols = stretchColumns;
        int total = 0;
        for (int w : m_minWidths)
            total += w;
        // The window cannot squeeze the table below the sum of the minimums.
        setMinimumWidth(total + verticalHeader()->width() + 2 * frameWidth() + 4);
        viewport()->installEventFilter(this);
        applyColumnPlan();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == viewport() && event->type() == QEvent::Resize)
            applyColumnPlan();
        return QTableView::eventFilter(watched, event);
    }

private:
    void applyColumnPlan()
    {
        if (m_minWidths.isEmpty())
            return;
        int total = 0;
        for (int w : m_minWidths)
            total += w;
        const int extra = viewport()->width() - total;
        const int n = m_stretchCols.size();
        for (int c = 0; c < m_minWidths.size(); ++c) {
            int w = m_minWidths.at(c);
            if (extra > 0 && n > 0 && m_stretchCols.contains(c)) {
                w += extra / n;
                if (c == m_stretchCols.last())
                    w += extra % n;
            }
            setColumnWidth(c, w);
        }
    }

    QVector<int> m_minWidths;
    QList<int> m_stretchCols;
};
} // namespace

void MainWindow::buildTable(QWidget *parent)
{
    m_table = new EditAwareTableView(parent);
    m_table->setModel(m_model);
    // Select individual cells (not whole rows), only on click.
    m_table->setSelectionBehavior(QAbstractItemView::SelectItems);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->verticalHeader()->setDefaultSectionSize(22);
    // Fixed row height: rows cannot be resized by the user or contents.
    m_table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    // Single click starts editing: drop-down for choice columns, inline edit for values.
    m_table->setEditTriggers(QAbstractItemView::AllEditTriggers);
    // Light-blue selection, only after click; no hover highlight.
    m_table->setStyleSheet(QStringLiteral(
        "QTableView { selection-background-color: #cfe8ff; selection-color: black; }"
        "QTableView::item:hover { background: transparent; }"));

    // Drop-down editors for the Function and Type columns.
    QStringList functions;
    for (ModbusFunction fn : allFunctions())
        functions << functionToString(fn);
    QStringList types;
    for (DataType t : allDataTypes())
        types << dataTypeToString(t);
    m_table->setItemDelegateForColumn(RegisterTableModel::ColFunction,
                                      new ComboBoxDelegate(functions, m_table));
    m_table->setItemDelegateForColumn(RegisterTableModel::ColType,
                                      new ComboBoxDelegate(types, m_table));
    QStringList formats;
    for (Radix r : allRadixes())
        formats << radixToString(r);
    m_table->setItemDelegateForColumn(RegisterTableModel::ColFormat,
                                      new ComboBoxDelegate(formats, m_table));
    // Centered check box for ReadOnly, without editor or cursor highlight.
    m_table->setItemDelegateForColumn(RegisterTableModel::ColReadOnly,
                                      new CheckBoxDelegate(m_table));

    // Column widths: fixed minimums; only Current value, Offset and Decimal
    // places grow when the window is resized.
    QHeaderView *header = m_table->horizontalHeader();
    header->setStretchLastSection(false);
    header->setSectionResizeMode(QHeaderView::Fixed);
    const QFontMetrics fm = m_table->fontMetrics();
    auto headerW = [&](int col) {
        const QString text = m_model->headerData(col, Qt::Horizontal).toString();
        return fm.horizontalAdvance(text) + 18;
    };
    auto charsW = [&](int chars) {
        return chars * fm.horizontalAdvance(QChar('0')) + 14;
    };

    QVector<int> mins(RegisterTableModel::ColumnCount, 100);
    mins[RegisterTableModel::ColAddress] =
        qMax(headerW(RegisterTableModel::ColAddress), charsW(4));
    mins[RegisterTableModel::ColAlias] = headerW(RegisterTableModel::ColAlias);
    mins[RegisterTableModel::ColCurrentValue] = 100; // as is
    mins[RegisterTableModel::ColReadOnly] = headerW(RegisterTableModel::ColReadOnly);
    mins[RegisterTableModel::ColFunction] = 200;  // 2x default
    mins[RegisterTableModel::ColType] = 250;      // drop-down readable
    mins[RegisterTableModel::ColFormat] = qMax(headerW(RegisterTableModel::ColFormat), charsW(5));
    mins[RegisterTableModel::ColMultiplier] = headerW(RegisterTableModel::ColMultiplier);
    mins[RegisterTableModel::ColOffset] = charsW(12);
    mins[RegisterTableModel::ColDecimals] = headerW(RegisterTableModel::ColDecimals);

    static_cast<EditAwareTableView *>(m_table)->setColumnPlan(
        mins, {RegisterTableModel::ColCurrentValue, RegisterTableModel::ColOffset,
               RegisterTableModel::ColDecimals});

    connect(m_table, &QTableView::customContextMenuRequested, this, &MainWindow::onTableContextMenu);

    // Delete selected rows with the Del key (only when the table has focus,
    // not while editing a cell).
    auto *delShortcut = new QShortcut(QKeySequence::Delete, m_table);
    delShortcut->setContext(Qt::WidgetShortcut);
    connect(delShortcut, &QShortcut::activated, this, &MainWindow::deleteSelectedRows);

    static_cast<QVBoxLayout *>(parent->layout())->addWidget(m_table, 1);
}

void MainWindow::deleteSelectedRows()
{
    const QModelIndexList selection = m_table->selectionModel()->selectedIndexes();
    if (selection.isEmpty())
        return;

    QList<int> rows;
    for (const QModelIndex &idx : selection)
        if (!rows.contains(idx.row()))
            rows.append(idx.row());
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (int row : rows)
        m_model->removeRows(row, 1);

    if (m_connected)
        emit requestStop();
}

void MainWindow::setupWorker()
{
    m_thread = new QThread(this);
    m_worker = new PollingWorker;
    m_worker->moveToThread(m_thread);

    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);

    connect(this, &MainWindow::requestStart, m_worker, &PollingWorker::start);
    connect(this, &MainWindow::requestStop, m_worker, &PollingWorker::stop);
    connect(this, &MainWindow::requestUpdateRegisters, m_worker, &PollingWorker::updateRegisters);
    connect(this, &MainWindow::requestWrite, m_worker, &PollingWorker::writeValue);

    // Inline edits (multiplier, offset, decimals, type, function, address...)
    // take effect on the next poll cycle without reconnecting.
    connect(m_model, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex &topLeft, const QModelIndex &bottomRight,
                   const QList<int> &roles) {
                Q_UNUSED(bottomRight);
                if (!m_connected)
                    return;
                if (topLeft.column() == RegisterTableModel::ColCurrentValue)
                    return; // runtime value, not a definition change
                if (!roles.isEmpty() && !roles.contains(Qt::EditRole)
                    && !roles.contains(Qt::CheckStateRole))
                    return;
                emit requestUpdateRegisters(m_model->registers());
            });

    connect(m_worker, &PollingWorker::connected, this, &MainWindow::onConnected);
    connect(m_worker, &PollingWorker::disconnected, this, &MainWindow::onDisconnected);
    connect(m_worker, &PollingWorker::reconnecting, this, &MainWindow::onReconnecting);
    connect(m_worker, &PollingWorker::portStatusChanged, this, &MainWindow::onPortStatusChanged);
    connect(m_worker, &PollingWorker::deviceStatusChanged, this, &MainWindow::onDeviceStatusChanged);
    connect(m_worker, &PollingWorker::pollStats, this, &MainWindow::onPollStats);
    connect(m_worker, &PollingWorker::statusMessage, this, &MainWindow::onStatusMessage);
    connect(m_worker, &PollingWorker::valueUpdated, this, &MainWindow::onValueUpdated);
    connect(m_worker, &PollingWorker::writeFinished, this, &MainWindow::onWriteFinished);

    m_thread->start();
}

ConnectionParams MainWindow::gatherParams() const
{
    ConnectionParams p;
    p.useTcp = m_tcpButton->isChecked();
    p.slaveId = m_slaveId->value();
    p.timeoutMs = m_timeout->value();
    p.pollIntervalMs = m_pollFreq->value();
    p.host = m_host->text();
    p.port = m_port->value();
    p.serialPort = m_serialPort->currentText();
    p.baud = m_baud->currentData().toInt();
    p.dataBits = m_dataBits->currentData().toInt();
    p.parity = m_parity->currentData().toChar().toLatin1();
    p.stopBits = m_stopBits->currentData().toInt();
    return p;
}

void MainWindow::applyParams(const ConnectionParams &p)
{
    if (p.useTcp)
        onModeTcp();
    else
        onModeSerial();
    m_slaveId->setValue(p.slaveId);
    m_timeout->setValue(p.timeoutMs);
    m_pollFreq->setValue(p.pollIntervalMs);
    m_host->setText(p.host);
    m_port->setValue(p.port);
    if (m_serialPort->findText(p.serialPort) < 0)
        m_serialPort->addItem(p.serialPort);
    m_serialPort->setCurrentText(p.serialPort);
    m_baud->setCurrentText(QString::number(p.baud));
    m_dataBits->setCurrentText(QString::number(p.dataBits));
    m_parity->setCurrentIndex(qMax(0, m_parity->findData(QChar(p.parity))));
    m_stopBits->setCurrentText(QString::number(p.stopBits));
}

void MainWindow::onConnectClicked()
{
    if (m_connected) {
        // Interrupt a poll cycle that may be waiting out read timeouts,
        // otherwise the queued stop() would run only after the whole cycle.
        m_worker->abort();
        emit requestStop();
        return;
    }
    if (m_model->registers().isEmpty()) {
        QMessageBox::information(this, windowTitle(),
                                 tr("Add at least one register before connecting."));
        return;
    }
    setStatus(tr("Connecting..."), false);
    m_connectButton->setEnabled(false);
    emit requestStart(gatherParams(), m_model->registers());
}

void MainWindow::onAddRegister()
{
    AddRegisterDialog dlg(this);
    if (dlg.exec() != QDialog::Accepted)
        return;

    RegisterEntry e = dlg.entry();
    m_model->addRegister(e);

    // "Add further registers of the same kind": consecutive addresses,
    // empty aliases.
    for (int i = 0; i < dlg.furtherCount(); ++i) {
        e.address += e.registerCount();
        e.alias.clear();
        m_model->addRegister(e);
    }

    if (m_connected) {
        // Restart polling to pick up the new register set.
        emit requestStop();
    }
}

void MainWindow::onEditRegister(const QModelIndex &index)
{
    if (!index.isValid())
        return;
    const int row = index.row();
    AddRegisterDialog dlg(this);
    dlg.setWindowTitle(tr("Edit register"));
    dlg.setAddFurtherVisible(false);
    dlg.setEntry(m_model->entry(row));
    if (dlg.exec() == QDialog::Accepted) {
        const RegisterEntry e = dlg.entry();
        // Multiplier/Offset/Decimal places are edited inline in the table and
        // are intentionally preserved here.
        m_model->setData(m_model->index(row, RegisterTableModel::ColAddress), e.address);
        m_model->setData(m_model->index(row, RegisterTableModel::ColAlias), e.alias);
        m_model->setData(m_model->index(row, RegisterTableModel::ColReadOnly),
                         e.readOnly ? Qt::Checked : Qt::Unchecked, Qt::CheckStateRole);
        m_model->setData(m_model->index(row, RegisterTableModel::ColFunction), functionToString(e.function));
        m_model->setData(m_model->index(row, RegisterTableModel::ColType), dataTypeToString(e.type));
        // Changes are pushed to the worker via the model's dataChanged handler.
    }
}

void MainWindow::onTableContextMenu(const QPoint &pos)
{
    const QModelIndex index = m_table->indexAt(pos);
    QMenu menu(this);
    QAction *editAct = menu.addAction(tr("Edit register..."));
    QAction *writeAct = menu.addAction(tr("Write value..."));
    menu.addSeparator();
    QAction *delAct = menu.addAction(tr("Delete register"));

    editAct->setEnabled(index.isValid());
    delAct->setEnabled(index.isValid());
    const RegisterEntry e = index.isValid() ? m_model->entry(index.row()) : RegisterEntry();
    writeAct->setEnabled(index.isValid() && !e.readOnly && m_connected);

    QAction *chosen = menu.exec(m_table->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;

    if (chosen == editAct) {
        onEditRegister(index);
    } else if (chosen == delAct) {
        m_model->removeRows(index.row(), 1);
        if (m_connected)
            emit requestStop();
    } else if (chosen == writeAct) {
        bool ok = false;
        const QString text = QInputDialog::getText(this, tr("Write value"),
                                                   tr("Value to write to address %1:").arg(e.address),
                                                   QLineEdit::Normal, QString(), &ok);
        if (ok)
            emit requestWrite(index.row(), text);
    }
}

void MainWindow::onModeTcp()
{
    m_tcpButton->setChecked(true);
    m_serialButton->setChecked(false);
    m_modeStack->setCurrentIndex(0);
}

void MainWindow::onModeSerial()
{
    m_tcpButton->setChecked(false);
    m_serialButton->setChecked(true);
    m_modeStack->setCurrentIndex(1);
}

void MainWindow::newConfig()
{
    m_model->clear();
    m_currentFile.clear();
    setWindowTitle(QStringLiteral("FAT Modbus Pool"));
}

void MainWindow::openConfig()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Open configuration"), QString(),
                                                      tr("XML files (*.xml);;All files (*)"));
    if (path.isEmpty())
        return;

    ConnectionParams params;
    QVector<RegisterEntry> regs;
    QString err;
    if (!ConfigSerializer::load(path, params, regs, &err)) {
        QMessageBox::warning(this, windowTitle(), tr("Failed to load: %1").arg(err));
        return;
    }
    applyParams(params);
    m_model->setRegisters(regs);
    m_currentFile = path;
    setWindowTitle(QStringLiteral("FAT Modbus Pool - %1").arg(path));
}

bool MainWindow::saveConfig()
{
    if (m_currentFile.isEmpty())
        return saveConfigAs();

    QString err;
    if (!ConfigSerializer::save(m_currentFile, gatherParams(), m_model->registers(), &err)) {
        QMessageBox::warning(this, windowTitle(), tr("Failed to save: %1").arg(err));
        return false;
    }
    return true;
}

bool MainWindow::saveConfigAs()
{
    QString path = QFileDialog::getSaveFileName(this, tr("Save configuration"), QString(),
                                                tr("XML files (*.xml)"));
    if (path.isEmpty())
        return false;
    if (!path.endsWith(QStringLiteral(".xml"), Qt::CaseInsensitive))
        path += QStringLiteral(".xml");

    QString err;
    if (!ConfigSerializer::save(path, gatherParams(), m_model->registers(), &err)) {
        QMessageBox::warning(this, windowTitle(), tr("Failed to save: %1").arg(err));
        return false;
    }
    m_currentFile = path;
    setWindowTitle(QStringLiteral("FAT Modbus Pool - %1").arg(path));
    return true;
}

void MainWindow::refreshSerialPorts()
{
    if (!m_serialPort)
        return;
    // Don't disturb the user while the drop-down is open.
    if (m_serialPort->view() && m_serialPort->view()->isVisible())
        return;

    const QStringList ports = availableSerialPorts();

    // Detect losing the port we are connected through (e.g. USB adapter
    // unplugged): the OS removes the COM port, but reads only time out.
    if (m_connected && m_serialButton->isChecked()) {
        const QString current = m_serialPort->currentText();
        if (!current.isEmpty() && !ports.contains(current)) {
            statusBar()->showMessage(tr("COM port %1 lost — disconnected").arg(current), 5000);
            m_pendingDisconnectReason = QStringLiteral("PORT %1 LOST").arg(current);
            m_worker->abort();
            emit requestStop();
        }
    }

    QStringList existing;
    for (int i = 0; i < m_serialPort->count(); ++i)
        existing << m_serialPort->itemText(i);
    if (existing == ports)
        return; // nothing changed

    const QString current = m_serialPort->currentText();
    QSignalBlocker block(m_serialPort);
    m_serialPort->clear();
    m_serialPort->addItems(ports);
    if (m_serialPort->count() == 0)
        m_serialPort->addItem(QStringLiteral("COM1"));

    const int idx = m_serialPort->findText(current);
    if (idx >= 0)
        m_serialPort->setCurrentIndex(idx);
    else if (!current.isEmpty())
        m_serialPort->setCurrentText(current);
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, tr("About FAT Modbus Pool"),
                       tr("<b>FAT Modbus Pool</b> v%1<br>"
                          "Modbus RTU/TCP service polling tool.<br>"
                          "Build by Fatec Automation Co")
                           .arg(QApplication::applicationVersion()));
}

void MainWindow::onConnected()
{
    setConnectedState(true);
    // Port is open; device response is confirmed by the first successful poll.
    setStatus(QStringLiteral("WAITING FOR DEVICE..."), false);
}

void MainWindow::onReconnecting(const QString &reason)
{
    // Session is still active (Disconnect button stays available).
    m_pollStatsLabel->clear();
    m_statusLine->setText(QStringLiteral("CONNECTION LOST (%1) — RECONNECTING...").arg(reason));
    m_statusLine->setStyleSheet(QStringLiteral("color: #c07000;"));
}

void MainWindow::onPollStats(qint64 elapsedMs)
{
    m_pollStatsLabel->setText(
        QStringLiteral("Last polling execution time: %1 ms").arg(elapsedMs));
}

void MainWindow::onDisconnected(const QString &reason)
{
    setConnectedState(false);
    onPortStatusChanged(false, QString());
    m_pollStatsLabel->clear();
    if (!m_pendingDisconnectReason.isEmpty()) {
        setStatus(m_pendingDisconnectReason, false);
        m_pendingDisconnectReason.clear();
    } else {
        setStatus(reason.isEmpty() ? QStringLiteral("NOT CONNECTED") : reason, false);
    }
}

void MainWindow::onPortStatusChanged(bool open, const QString &info)
{
    if (open) {
        m_portStatus->setText(tr("Port: OPEN (%1)").arg(info));
        m_portStatus->setStyleSheet(QStringLiteral("color: #0a7d00;"));
    } else {
        m_portStatus->setText(tr("Port: CLOSED"));
        m_portStatus->setStyleSheet(QStringLiteral("color: #888;"));
    }
}

void MainWindow::onDeviceStatusChanged(bool responding)
{
    if (responding) {
        m_statusLine->setText(QStringLiteral("CONNECTED"));
        m_statusLine->setStyleSheet(QStringLiteral("color: #0a7d00;"));
    } else {
        m_statusLine->setText(QStringLiteral("NO RESPONSE"));
        m_statusLine->setStyleSheet(QStringLiteral("color: #c07000;"));
    }
}

void MainWindow::onStatusMessage(const QString &message)
{
    statusBar()->showMessage(message, 3000);
}

void MainWindow::onValueUpdated(int row, const QString &value, bool valid)
{
    // Don't clobber the cell the user is currently editing: a dataChanged on
    // the edited index would reset the open editor's content on every poll.
    auto *tv = static_cast<EditAwareTableView *>(m_table);
    if (tv->isEditing()) {
        const QModelIndex cur = m_table->currentIndex();
        if (cur.row() == row && cur.column() == RegisterTableModel::ColCurrentValue)
            return;
    }
    m_model->updateValue(row, value, valid);
}

void MainWindow::onWriteFinished(int row, bool ok, const QString &error)
{
    Q_UNUSED(row);
    if (!ok)
        QMessageBox::warning(this, windowTitle(), tr("Write failed: %1").arg(error));
    else
        statusBar()->showMessage(tr("Write OK"), 2000);
}

void MainWindow::setConnectedState(bool connected)
{
    m_connected = connected;
    m_connectButton->setEnabled(true);
    m_connectButton->setText(connected ? tr("Disconnect") : tr("Connect"));
    m_connectButton->setIcon(style()->standardIcon(connected ? QStyle::SP_DialogNoButton
                                                             : QStyle::SP_DialogYesButton));
    m_tcpButton->setEnabled(!connected);
    m_serialButton->setEnabled(!connected);
    m_modeStack->setEnabled(!connected);
    m_slaveId->setEnabled(!connected);
    m_timeout->setEnabled(!connected);
    m_pollFreq->setEnabled(!connected);
}

void MainWindow::setStatus(const QString &text, bool connected)
{
    m_statusLine->setText(text);
    m_statusLine->setStyleSheet(connected ? QStringLiteral("color: #0a0;")
                                          : QStringLiteral("color: #555;"));
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    emit requestStop();
    event->accept();
}
