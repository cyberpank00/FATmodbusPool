#pragma once

#include <QString>
#include <QVector>

#include "model/RegisterEntry.h"
#include "modbus/ModbusClient.h"

// Persists the register table and connection settings to/from XML.
namespace ConfigSerializer {

bool save(const QString &path,
          const ConnectionParams &params,
          const QVector<RegisterEntry> &registers,
          QString *error = nullptr);

bool load(const QString &path,
          ConnectionParams &params,
          QVector<RegisterEntry> &registers,
          QString *error = nullptr);

} // namespace ConfigSerializer
