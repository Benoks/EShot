#include <QtTest>

#include "core/ApplicationInstanceCommand.h"

class ApplicationInstanceCommandTests : public QObject
{
    Q_OBJECT

private slots:
    void choosesExplicitCommands();
    void opensControlForAPlainSecondaryLaunch();
    void roundTripsControlCommand();
    void saveTargetBelongsToOneCommand()
    {
        using namespace ApplicationInstanceCommand;
        const QString path = QDir::temp().absoluteFilePath(QStringLiteral("Çekim A\nB.jpg"));
        QString received;
        const QByteArray wire = toWire(Capture, path);
        QCOMPARE(wire.count('\n'), 1);
        QCOMPARE(fromWire(wire, &received), Capture);
        QCOMPARE(received, path);
        QCOMPARE(fromWire(toWire(Capture), &received), Capture);
        QVERIFY(received.isEmpty());
        QCOMPARE(fromWire(toWire(Capture, QStringLiteral("relative.png")), &received), None);
        QCOMPARE(fromWire("save !!!!\n", &received), None);
    }
    void rejectsUnknownWireCommands();
};

void ApplicationInstanceCommandTests::choosesExplicitCommands()
{
        QCOMPARE(ApplicationInstanceCommand::fromInvocation(true, false, false, false, false),
             ApplicationInstanceCommand::Capture);
        QCOMPARE(ApplicationInstanceCommand::fromInvocation(false, true, false, false, false),
             ApplicationInstanceCommand::Settings);
        QCOMPARE(ApplicationInstanceCommand::fromInvocation(false, false, true, false, false),
             ApplicationInstanceCommand::Capture);
        QCOMPARE(ApplicationInstanceCommand::fromInvocation(false, false, false, true, false),
                 ApplicationInstanceCommand::Quit);
}

void ApplicationInstanceCommandTests::opensControlForAPlainSecondaryLaunch()
{
        QCOMPARE(ApplicationInstanceCommand::fromInvocation(false, false, false, false, true),
             ApplicationInstanceCommand::Control);
        QCOMPARE(ApplicationInstanceCommand::fromInvocation(false, false, false, false, false),
             ApplicationInstanceCommand::None);
}

void ApplicationInstanceCommandTests::roundTripsControlCommand()
{
    QCOMPARE(ApplicationInstanceCommand::fromWire(QByteArrayLiteral("control\n")),
             ApplicationInstanceCommand::Control);
    QCOMPARE(ApplicationInstanceCommand::toWire(ApplicationInstanceCommand::Control),
             QByteArrayLiteral("control\n"));
}

void ApplicationInstanceCommandTests::rejectsUnknownWireCommands()
{
    QCOMPARE(ApplicationInstanceCommand::fromWire(QByteArrayLiteral("capture\n")),
             ApplicationInstanceCommand::Capture);
        QCOMPARE(ApplicationInstanceCommand::fromWire(QByteArrayLiteral("settings\n")),
                 ApplicationInstanceCommand::Settings);
        QCOMPARE(ApplicationInstanceCommand::fromWire(QByteArrayLiteral("quit\n")),
                 ApplicationInstanceCommand::Quit);
    QCOMPARE(ApplicationInstanceCommand::fromWire(QByteArrayLiteral("unknown\n")),
             ApplicationInstanceCommand::None);
}

QTEST_APPLESS_MAIN(ApplicationInstanceCommandTests)
#include "ApplicationInstanceCommandTests.moc"
