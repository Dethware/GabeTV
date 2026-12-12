#include "ButtonSocket.h"
#include "Client.h"
#include "Ssap.h"
#include "TvService.h"
#include "WakeOnLan.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcMain, "tvlink")

// The TV link: the only program that talks to the TV over its cable. "tvlink serve" is the
// service (tvlink.service); anything else is a command for it (Client.h). See
// DEVELOPMENT.md for how the parts fit.
int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("tvlink"));

    const QStringList arguments = app.arguments().mid(1);
    if (arguments.value(0) != QLatin1String("serve"))
        return runClient(arguments);

    Ssap ssap;
    ButtonSocket buttons(&ssap);
    WakeOnLan wake;
    TvService service(&ssap, &buttons, &wake);

    // A user unit in the graphical session: the session bus is there. If it isn't, or the
    // name is taken, systemd starts the service again a second later.
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(QStringLiteral("/local/tvlink"), &service,
                            QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals
                                | QDBusConnection::ExportAllProperties)
        || !bus.registerService(QStringLiteral("local.tvlink"))) {
        qCCritical(lcMain) << "can't offer local.tvlink on the session bus:" << bus.lastError().message();
        return 1;
    }
    return app.exec();
}
