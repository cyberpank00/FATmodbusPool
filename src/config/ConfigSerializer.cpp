#include "config/ConfigSerializer.h"

#include <QFile>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace ConfigSerializer {

bool save(const QString &path, const ConnectionParams &params,
          const QVector<RegisterEntry> &registers, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) *error = file.errorString();
        return false;
    }

    QXmlStreamWriter xml(&file);
    xml.setAutoFormatting(true);
    xml.writeStartDocument();
    xml.writeStartElement(QStringLiteral("FATmodbusPool"));
    xml.writeAttribute(QStringLiteral("version"), QStringLiteral("1"));

    xml.writeStartElement(QStringLiteral("Connection"));
    xml.writeTextElement(QStringLiteral("Mode"),
                         params.useTcp ? QStringLiteral("TCP") : QStringLiteral("Serial"));
    xml.writeTextElement(QStringLiteral("SlaveId"), QString::number(params.slaveId));
    xml.writeTextElement(QStringLiteral("TimeoutMs"), QString::number(params.timeoutMs));
    xml.writeTextElement(QStringLiteral("PollIntervalMs"), QString::number(params.pollIntervalMs));
    xml.writeTextElement(QStringLiteral("Host"), params.host);
    xml.writeTextElement(QStringLiteral("Port"), QString::number(params.port));
    xml.writeTextElement(QStringLiteral("SerialPort"), params.serialPort);
    xml.writeTextElement(QStringLiteral("Baud"), QString::number(params.baud));
    xml.writeTextElement(QStringLiteral("DataBits"), QString::number(params.dataBits));
    xml.writeTextElement(QStringLiteral("Parity"), QString(QChar(params.parity)));
    xml.writeTextElement(QStringLiteral("StopBits"), QString::number(params.stopBits));
    xml.writeEndElement(); // Connection

    xml.writeStartElement(QStringLiteral("Registers"));
    for (const RegisterEntry &e : registers) {
        xml.writeStartElement(QStringLiteral("Register"));
        xml.writeAttribute(QStringLiteral("address"), QString::number(e.address));
        xml.writeAttribute(QStringLiteral("alias"), e.alias);
        xml.writeAttribute(QStringLiteral("readOnly"), e.readOnly ? QStringLiteral("true") : QStringLiteral("false"));
        xml.writeAttribute(QStringLiteral("function"), QString::number(static_cast<int>(e.function)));
        xml.writeAttribute(QStringLiteral("type"), dataTypeToString(e.type));
        xml.writeAttribute(QStringLiteral("format"), radixToString(e.radix));
        xml.writeAttribute(QStringLiteral("multiplier"), QString::number(e.multiplier, 'g', 12));
        xml.writeAttribute(QStringLiteral("offset"), QString::number(e.offset, 'g', 12));
        xml.writeAttribute(QStringLiteral("decimals"), QString::number(e.decimals));
        xml.writeEndElement();
    }
    xml.writeEndElement(); // Registers

    xml.writeEndElement(); // FATmodbusPool
    xml.writeEndDocument();

    file.close();
    return true;
}

bool load(const QString &path, ConnectionParams &params,
          QVector<RegisterEntry> &registers, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) *error = file.errorString();
        return false;
    }

    registers.clear();
    QXmlStreamReader xml(&file);

    while (!xml.atEnd() && !xml.hasError()) {
        const auto token = xml.readNext();
        if (token != QXmlStreamReader::StartElement)
            continue;

        const QStringView name = xml.name();

        if (name == QStringLiteral("Mode")) {
            params.useTcp = xml.readElementText().compare(QStringLiteral("Serial"), Qt::CaseInsensitive) != 0;
        } else if (name == QStringLiteral("SlaveId")) {
            params.slaveId = xml.readElementText().toInt();
        } else if (name == QStringLiteral("TimeoutMs")) {
            params.timeoutMs = xml.readElementText().toInt();
        } else if (name == QStringLiteral("PollIntervalMs")) {
            params.pollIntervalMs = xml.readElementText().toInt();
        } else if (name == QStringLiteral("Host")) {
            params.host = xml.readElementText();
        } else if (name == QStringLiteral("Port")) {
            params.port = xml.readElementText().toInt();
        } else if (name == QStringLiteral("SerialPort")) {
            params.serialPort = xml.readElementText();
        } else if (name == QStringLiteral("Baud")) {
            params.baud = xml.readElementText().toInt();
        } else if (name == QStringLiteral("DataBits")) {
            params.dataBits = xml.readElementText().toInt();
        } else if (name == QStringLiteral("Parity")) {
            const QString p = xml.readElementText();
            params.parity = p.isEmpty() ? 'N' : p.at(0).toLatin1();
        } else if (name == QStringLiteral("StopBits")) {
            params.stopBits = xml.readElementText().toInt();
        } else if (name == QStringLiteral("Register")) {
            const QXmlStreamAttributes a = xml.attributes();
            RegisterEntry e;
            e.address = a.value(QStringLiteral("address")).toInt();
            e.alias = a.value(QStringLiteral("alias")).toString();
            e.readOnly = a.value(QStringLiteral("readOnly")).toString().compare(QStringLiteral("false"), Qt::CaseInsensitive) != 0;
            bool fnOk = false;
            const int fn = a.value(QStringLiteral("function")).toInt(&fnOk);
            e.function = fnOk ? static_cast<ModbusFunction>(fn) : ModbusFunction::ReadHoldingRegisters;
            e.type = dataTypeFromString(a.value(QStringLiteral("type")).toString());
            e.radix = radixFromString(a.value(QStringLiteral("format")).toString()); // Dec if absent
            e.multiplier = a.value(QStringLiteral("multiplier")).toDouble();
            e.offset = a.value(QStringLiteral("offset")).toDouble();
            e.decimals = a.value(QStringLiteral("decimals")).toInt();
            registers.append(e);
        }
    }

    if (xml.hasError()) {
        if (error) *error = xml.errorString();
        return false;
    }
    return true;
}

} // namespace ConfigSerializer
