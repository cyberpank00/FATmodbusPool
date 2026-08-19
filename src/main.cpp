#include <QApplication>
#include <QIcon>
#include <QMetaType>
#include <QVector>

#include "MainWindow.h"
#include "model/RegisterEntry.h"
#include "modbus/ModbusClient.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("FAT Modbus Pool"));
    QApplication::setOrganizationName(QStringLiteral("LLC FATEC"));
#ifdef APP_VERSION_STR
    QApplication::setApplicationVersion(QStringLiteral(APP_VERSION_STR));
#endif
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/media/icon_fa.ico")));

    // No up/down arrows in any numeric input fields (incl. in-table editors).
    app.setStyleSheet(QStringLiteral(
        "QAbstractSpinBox { qproperty-buttonSymbols: NoButtons; }"));

    // Required for queued signal/slot connections across threads.
    qRegisterMetaType<ConnectionParams>("ConnectionParams");
    qRegisterMetaType<RegisterEntry>("RegisterEntry");
    qRegisterMetaType<QVector<RegisterEntry>>("QVector<RegisterEntry>");

    MainWindow w;
    w.show();
    return app.exec();
}
