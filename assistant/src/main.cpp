#include "AssistantService.h"
#include "Client.h"
#include "SoundDip.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcMain, "assistant")

// The voice assistant. "assistant serve" is the service and "assistant restore-sound" its
// clean-up (both for assistant.service); anything else is a command for the service
// (Client.h). See DEVELOPMENT.md for how the parts fit.
int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("assistant"));

    const QStringList arguments = app.arguments().mid(1);
    if (arguments.value(0) == QLatin1String("restore-sound")) {
        SoundDip().restore();
        return 0;
    }
    if (arguments.value(0) != QLatin1String("serve"))
        return runClient(arguments);

    AssistantService service(QCoreApplication::applicationDirPath() + QStringLiteral("/models"));

    // If the bus isn't there or the name is taken, systemd starts the service again.
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(QStringLiteral("/local/assistant"), &service,
                            QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals
                                | QDBusConnection::ExportAllProperties)
        || !bus.registerService(QStringLiteral("local.assistant"))) {
        qCCritical(lcMain) << "can't offer local.assistant on the session bus:" << bus.lastError().message();
        return 1;
    }
    return app.exec();
}
