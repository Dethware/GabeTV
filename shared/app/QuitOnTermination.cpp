#include "QuitOnTermination.h"

#include <QCoreApplication>
#include <QSocketNotifier>

#include <csignal>
#include <sys/eventfd.h>
#include <unistd.h>

namespace {

int quitFd = -1;

// A signal handler may only do async-signal-safe things: write to the eventfd, and the event
// loop picks it up.
void requestQuit(int)
{
    const quint64 one = 1;
    [[maybe_unused]] auto written = ::write(quitFd, &one, sizeof(one));
}

} // namespace

void quitOnTermination(QCoreApplication &app)
{
    quitFd = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (quitFd < 0)
        return;
    auto *notifier = new QSocketNotifier(quitFd, QSocketNotifier::Read, &app);
    QObject::connect(notifier, &QSocketNotifier::activated, &app, [&app] {
        quint64 value = 0;
        [[maybe_unused]] auto drained = ::read(quitFd, &value, sizeof(value));
        app.quit();
    });

    struct sigaction action = {};
    action.sa_handler = requestQuit;
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);
}
