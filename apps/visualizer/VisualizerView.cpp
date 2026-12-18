#include "VisualizerView.h"

#include "ProjectMSupport.h"

#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QOpenGLFramebufferObject>
#include <QtQuick/qquickopenglutils.h>

#include <projectM-4/projectM.h>

#include <algorithm>
#include <vector>

Q_LOGGING_CATEGORY(lcView, "visualizer.view")

namespace {

// Every view's renderer draws on the same render thread. Loading a preset compiles its shaders
// (3 ms usually, up to 40), so when many views change at once (a page of the browser), one of
// them loads per frame and the others wait for the next.
QElapsedTimer sinceLastLoad;
constexpr qint64 LoadSpacingMs = 8;

bool mayLoadNow()
{
    if (sinceLastLoad.isValid() && sinceLastLoad.elapsed() < LoadSpacingMs)
        return false;
    sinceLastLoad.start();
    return true;
}

class ProjectMRenderer : public QQuickFramebufferObject::Renderer
{
public:
    ~ProjectMRenderer() override
    {
        // On the render thread with the context current, as projectM needs.
        if (m_projectM)
            projectm_destroy(m_projectM);
    }

    QOpenGLFramebufferObject *createFramebufferObject(const QSize &size) override
    {
        m_size = size;
        if (m_projectM)
            projectm_set_window_size(m_projectM, size_t(size.width()), size_t(size.height()));
        QOpenGLFramebufferObjectFormat format;
        format.setAttachment(QOpenGLFramebufferObject::NoAttachment);
        return new QOpenGLFramebufferObject(size, format);
    }

    void synchronize(QQuickFramebufferObject *item) override
    {
        auto *view = static_cast<VisualizerView *>(item);
        m_sound = view->sound();
        m_running = view->running();
        m_transitionSeconds = view->transitionSeconds();
        if (view->preset() != m_preset) {
            m_preset = view->preset();
            m_presetPending = !m_preset.isEmpty();
        }
        if (view->texturesFolder() != m_texturesFolder) {
            m_texturesFolder = view->texturesFolder();
            m_texturesPending = true;
        }
        for (const Problem &problem : m_problems)
            view->reportProblem(problem.preset, problem.message, problem.shown);
        m_problems.clear();
    }

    void render() override
    {
        if (!m_projectM && !create())
            return;
        if (m_texturesPending) {
            const QByteArray folder = m_texturesFolder.toLocal8Bit();
            const char *paths[] = {folder.constData()};
            projectm_set_texture_search_paths(m_projectM, paths, folder.isEmpty() ? 0 : 1);
            m_texturesPending = false;
        }
        bool waiting = false;
        if (m_presetPending && !mayLoadNow()) {
            waiting = true;
        } else if (m_presetPending) {
            projectm_set_soft_cut_duration(m_projectM, m_transitionSeconds);
            // The first preset starts at once; later ones blend over, unless there is no
            // transition.
            const bool smooth = m_shownOne && m_transitionSeconds > 0;
            m_loadFailed = false;
            QStringList logged;
            {
                LoadLog log;
                projectm_load_preset_file(m_projectM, m_preset.toLocal8Bit().constData(), smooth);
                logged = LoadLog::flaws(log.messages());
            }
            if (!m_loadFailed && !logged.isEmpty()) {
                qCWarning(lcView) << "preset loaded with problems:" << m_preset << logged;
                m_problems.push_back({m_preset, logged.join(QStringLiteral("; ")), true});
            }
            m_shownOne = true;
            m_presetPending = false;
        }
        feedSound();
        projectm_opengl_render_frame_fbo(m_projectM, framebufferObject()->handle());
        // projectM leaves GL state as it likes; Qt Quick expects its own.
        QQuickOpenGLUtils::resetOpenGLState();
        // The picture moves by itself: the next frame right away.
        if (m_running || waiting)
            update();
    }

private:
    bool create()
    {
        m_projectM = projectm_create_with_opengl_load_proc(glFunction, nullptr);
        if (!m_projectM) {
            if (!m_createFailed)
                qCCritical(lcView) << "projectM can't start in this GL context";
            m_createFailed = true;
            return false;
        }
        qCInfo(lcView) << "projectM" << projectm_get_version_string();
        projectm_set_window_size(m_projectM, size_t(m_size.width()), size_t(m_size.height()));
        // Presets change only when we say so.
        projectm_set_preset_locked(m_projectM, true);
        projectm_set_hard_cut_enabled(m_projectM, false);
        projectm_set_preset_switch_failed_event_callback(m_projectM, &ProjectMRenderer::presetFailed, this);
        return true;
    }

    void feedSound()
    {
        if (!m_sound)
            return;
        m_sound->read(m_soundCursor, m_samples);
        // projectM takes at most this many per channel in one call and drops the rest.
        const size_t perCall = projectm_pcm_get_max_samples();
        const size_t frames = m_samples.size() / SoundCapture::Channels;
        for (size_t start = 0; start < frames; start += perCall) {
            const size_t count = std::min(perCall, frames - start);
            projectm_pcm_add_float(m_projectM, m_samples.data() + start * SoundCapture::Channels,
                                   unsigned(count), PROJECTM_STEREO);
        }
    }

    // On the render thread, from projectm_load_preset_file.
    static void presetFailed(const char *preset, const char *message, void *self)
    {
        qCWarning(lcView) << "preset failed:" << preset << message;
        auto *renderer = static_cast<ProjectMRenderer *>(self);
        renderer->m_loadFailed = true;
        renderer->m_problems.push_back({QString::fromLocal8Bit(preset), QString::fromUtf8(message), false});
    }

    projectm_handle m_projectM = nullptr;
    bool m_createFailed = false;
    QSize m_size;
    QPointer<SoundCapture> m_sound;
    quint64 m_soundCursor = 0;
    std::vector<float> m_samples;
    QString m_preset;
    bool m_presetPending = false;
    bool m_shownOne = false;
    double m_transitionSeconds = 3.0;
    QString m_texturesFolder;
    bool m_texturesPending = false;
    bool m_running = true;
    // A preset projectM couldn't load, or loaded with parts replaced (shown), until synchronize
    // hands it to the item.
    struct Problem
    {
        QString preset;
        QString message;
        bool shown;
    };
    std::vector<Problem> m_problems;
    bool m_loadFailed = false;
};

} // namespace

VisualizerView::VisualizerView(QQuickItem *parent)
    : QQuickFramebufferObject(parent)
{
}

QQuickFramebufferObject::Renderer *VisualizerView::createRenderer() const
{
    return new ProjectMRenderer;
}

void VisualizerView::setSound(SoundCapture *sound)
{
    if (m_sound == sound)
        return;
    m_sound = sound;
    emit soundChanged();
    update();
}

void VisualizerView::setPreset(const QString &preset)
{
    if (m_preset == preset)
        return;
    m_preset = preset;
    emit presetChanged();
    update();
}

void VisualizerView::setTransitionSeconds(double seconds)
{
    if (qFuzzyCompare(m_transitionSeconds, seconds))
        return;
    m_transitionSeconds = seconds;
    emit transitionSecondsChanged();
}

void VisualizerView::setTexturesFolder(const QString &folder)
{
    if (m_texturesFolder == folder)
        return;
    m_texturesFolder = folder;
    emit texturesFolderChanged();
    update();
}

void VisualizerView::setRunning(bool running)
{
    if (m_running == running)
        return;
    m_running = running;
    emit runningChanged();
    update();
}

void VisualizerView::reportProblem(const QString &preset, const QString &message, bool shown)
{
    QMetaObject::invokeMethod(
        this,
        [this, preset, message, shown] {
            if (shown)
                emit presetFlawed(preset, message);
            else
                emit presetFailed(preset, message);
        },
        Qt::QueuedConnection);
}
