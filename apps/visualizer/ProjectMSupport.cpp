#include "ProjectMSupport.h"

#include <QOpenGLContext>

#include <projectM-4/logging.h>

void *glFunction(const char *name, void *)
{
    QOpenGLContext *context = QOpenGLContext::currentContext();
    return context ? reinterpret_cast<void *>(context->getProcAddress(name)) : nullptr;
}

namespace {

void collect(const char *message, projectm_log_level, void *log)
{
    QString line = QString::fromUtf8(message).section(QLatin1Char('\n'), 0, 0).trimmed();
    if (!line.isEmpty())
        static_cast<QStringList *>(log)->append(line.left(300));
}

} // namespace

QStringList LoadLog::flaws(const QStringList &messages)
{
    QStringList flaws;
    for (const QString &message : messages)
        if (!message.startsWith(QLatin1String("[TextureManager]")))
            flaws.append(message);
    return flaws;
}

LoadLog::LoadLog()
{
    projectm_set_log_level(PROJECTM_LOG_LEVEL_WARN, true);
    projectm_set_log_callback(&collect, true, &m_messages);
}

LoadLog::~LoadLog()
{
    projectm_set_log_callback(nullptr, true, nullptr);
}
