#include "ApplicationInstanceCommand.h"

#include <QDir>

namespace ApplicationInstanceCommand {

Command fromInvocation(bool captureRequested,
                       bool settingsRequested,
                       bool saveRequested,
                       bool quitRequested,
                       bool defaultToControl)
{
    if (quitRequested)
        return Quit;
    if (captureRequested || saveRequested)
        return Capture;
    if (settingsRequested)
        return Settings;
    if (defaultToControl)
        return Control;
    return None;
}

QByteArray toWire(Command command, const QString &savePath)
{
    if (command == Capture && !savePath.isEmpty())
        return "save " + savePath.toUtf8().toBase64() + '\n';
    switch (command) {
    case Capture: return QByteArrayLiteral("capture\n");
    case Settings: return QByteArrayLiteral("settings\n");
    case Control: return QByteArrayLiteral("control\n");
    case Quit: return QByteArrayLiteral("quit\n");
    case None: return {};
    }
    return {};
}

Command fromWire(const QByteArray &wireCommand, QString *savePath)
{
    if (savePath)
        savePath->clear();
    const QByteArray command = wireCommand.trimmed();
    if (command.startsWith("save ")) {
        const auto decoded = QByteArray::fromBase64Encoding(
            command.mid(5), QByteArray::AbortOnBase64DecodingErrors);
        if (!decoded || decoded.decoded.contains('\0'))
            return None;
        const QString path = QString::fromUtf8(decoded.decoded);
        if (!QDir::isAbsolutePath(path) || path.toUtf8() != decoded.decoded)
            return None;
        if (savePath)
            *savePath = path;
        return Capture;
    }
    if (command == QByteArrayLiteral("capture"))
        return Capture;
    if (command == QByteArrayLiteral("settings"))
        return Settings;
    if (command == QByteArrayLiteral("control"))
        return Control;
    if (command == QByteArrayLiteral("quit"))
        return Quit;
    return None;
}

}
