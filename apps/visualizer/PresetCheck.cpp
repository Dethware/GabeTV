#include "PresetCheck.h"

#include "PresetLibrary.h"
#include "ProjectMSupport.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QSet>

#include <projectM-4/projectM.h>

#include <cmath>
#include <numbers>
#include <vector>

Q_LOGGING_CATEGORY(lcCheck, "visualizer.check")

namespace {

constexpr QSize DrawSize(512, 288);
// What is measured: the picture made smaller, which is enough for how bright and how still.
constexpr QSize MeasureSize(64, 36);
constexpr int Fps = 60;
constexpr int SampleRate = 48000;
// Drawn for this long; measured after the first second (many start from black and fade in).
constexpr double DrawSeconds = 3.0;
constexpr double SettleSeconds = 1.0;
constexpr double JumpSize = 0.1;

// A made-up piece of music: a kick on every beat at 120 a minute, a hi-hat between, a chord
// that swells slowly. Enough for presets that follow bass, mids and treble.
class TestSound
{
public:
    // `frames` stereo frames, interleaved.
    void fill(std::vector<float> &samples, int frames)
    {
        constexpr double Tau = 2 * std::numbers::pi;
        samples.resize(size_t(frames) * 2);
        for (int i = 0; i < frames; ++i, ++m_sample) {
            const double t = double(m_sample) / SampleRate;
            const double beat = std::fmod(t, 0.5);
            const double kick = std::sin(Tau * 50 * beat + 12 * (1 - std::exp(-beat * 30))) * std::exp(-beat * 8);
            const double offBeat = std::fmod(t + 0.25, 0.5);
            const double hat = noise() * std::exp(-offBeat * 60);
            const double swell = 0.6 + 0.4 * std::sin(Tau * 0.25 * t);
            const double left = std::sin(Tau * 220 * t) + std::sin(Tau * 277.2 * t) + std::sin(Tau * 329.6 * t);
            const double right = std::sin(Tau * 220.5 * t) + std::sin(Tau * 277.7 * t) + std::sin(Tau * 330.1 * t);
            samples[size_t(i) * 2] = float(0.55 * kick + 0.25 * hat + 0.1 * swell * left);
            samples[size_t(i) * 2 + 1] = float(0.55 * kick + 0.25 * hat + 0.1 * swell * right);
        }
    }

private:
    double noise()
    {
        m_noise = m_noise * 1664525u + 1013904223u;
        return double(m_noise) / 2147483648.0 - 1.0;
    }

    qint64 m_sample = 0;
    quint32 m_noise = 1;
};

QSet<QString> alreadyChecked(const QString &results)
{
    QSet<QString> checked;
    QFile file(results);
    if (!file.open(QIODevice::ReadOnly))
        return checked;
    while (!file.atEnd()) {
        const QJsonObject line = QJsonDocument::fromJson(file.readLine()).object();
        if (line.contains(QLatin1String("preset")))
            checked.insert(line.value(QLatin1String("preset")).toString());
    }
    return checked;
}

void presetFailed(const char *, const char *message, void *failure)
{
    *static_cast<QString *>(failure) = QString::fromUtf8(message).section(QLatin1Char('\n'), 0, 0);
}

} // namespace

int PresetCheck::run() const
{
    QOffscreenSurface surface;
    surface.setFormat(QSurfaceFormat::defaultFormat());
    surface.create();
    QOpenGLContext context;
    context.setFormat(QSurfaceFormat::defaultFormat());
    if (!context.create() || !context.makeCurrent(&surface)) {
        qCCritical(lcCheck) << "no OpenGL context";
        return 1;
    }
    QOpenGLFunctions *gl = context.functions();

    QOpenGLFramebufferObjectFormat format;
    format.setAttachment(QOpenGLFramebufferObject::NoAttachment);
    QOpenGLFramebufferObject frame(DrawSize, format);
    QOpenGLFramebufferObject measured(MeasureSize, format);

    projectm_handle projectM = projectm_create_with_opengl_load_proc(glFunction, nullptr);
    if (!projectM) {
        qCCritical(lcCheck) << "projectM can't start in this GL context";
        return 1;
    }
    projectm_set_window_size(projectM, size_t(DrawSize.width()), size_t(DrawSize.height()));
    projectm_set_preset_locked(projectM, true);
    projectm_set_hard_cut_enabled(projectM, false);
    // Each from black, not from the picture of the one before.
    projectm_set_preset_start_clean(projectM, true);
    projectm_set_fps(projectM, Fps);
    const QByteArray textures = texturesFolder.toLocal8Bit();
    const char *texturePaths[] = {textures.constData()};
    projectm_set_texture_search_paths(projectM, texturePaths, 1);
    QString failure;
    projectm_set_preset_switch_failed_event_callback(projectM, &presetFailed, &failure);

    const QList<QString> presets = PresetLibrary::find(presetsFolder);
    const QSet<QString> checked = alreadyChecked(results);
    QDir().mkpath(QFileInfo(results).absolutePath());
    QFile out(results);
    if (!out.open(QIODevice::Append)) {
        qCCritical(lcCheck) << "can't write" << results << out.errorString();
        return 1;
    }
    qCInfo(lcCheck, "%lld presets, %lld checked before", qlonglong(presets.size()), qlonglong(checked.size()));

    TestSound sound;
    std::vector<float> samples;
    const int pixels = MeasureSize.width() * MeasureSize.height();
    std::vector<uchar> rgba(size_t(pixels) * 4);
    std::vector<float> luma(static_cast<size_t>(pixels)), previousLuma(static_cast<size_t>(pixels));
    const int frames = int(DrawSeconds * Fps);
    const int settleFrames = int(SettleSeconds * Fps);
    double clock = 0;
    int done = 0;
    QElapsedTimer total;
    total.start();

    for (const QString &preset : presets) {
        if (checked.contains(preset))
            continue;
        if (limit > 0 && done >= limit)
            break;

        QJsonObject result{{QStringLiteral("preset"), preset}};
        failure.clear();
        QElapsedTimer loading;
        loading.start();
        QStringList problems;
        {
            LoadLog log;
            projectm_load_preset_file(projectM, QDir(presetsFolder).filePath(preset).toLocal8Bit().constData(), false);
            problems = log.messages();
        }
        result.insert(QStringLiteral("loadMs"), int(loading.elapsed()));

        if (!failure.isEmpty()) {
            result.insert(QStringLiteral("failed"), failure);
        } else {
            if (!problems.isEmpty())
                result.insert(QStringLiteral("problems"), QJsonArray::fromStringList(problems));
            double brightness = 0, motion = 0, previousMean = -1;
            int jumps = 0, measuredFrames = 0;
            for (int i = 0; i < frames; ++i) {
                projectm_set_frame_time(projectM, clock);
                clock += 1.0 / Fps;
                sound.fill(samples, SampleRate / Fps);
                projectm_pcm_add_float(projectM, samples.data(), unsigned(SampleRate / Fps), PROJECTM_STEREO);
                projectm_opengl_render_frame_fbo(projectM, frame.handle());
                if (i < settleFrames - 1)
                    continue;

                QOpenGLFramebufferObject::blitFramebuffer(&measured, &frame, GL_COLOR_BUFFER_BIT, GL_LINEAR);
                measured.bind();
                gl->glReadPixels(0, 0, MeasureSize.width(), MeasureSize.height(), GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
                measured.release();
                double mean = 0, change = 0;
                for (int p = 0; p < pixels; ++p) {
                    const uchar *c = &rgba[size_t(p) * 4];
                    luma[size_t(p)] = (0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]) / 255.0f;
                    mean += luma[size_t(p)];
                    change += std::abs(luma[size_t(p)] - previousLuma[size_t(p)]);
                }
                mean /= pixels;
                change /= pixels;
                // The first measured frame only gives the one to compare the next with.
                if (previousMean >= 0) {
                    brightness += mean;
                    motion += change;
                    jumps += std::abs(mean - previousMean) >= JumpSize;
                    ++measuredFrames;
                }
                previousMean = mean;
                std::swap(luma, previousLuma);
            }
            const double seconds = double(measuredFrames) / Fps;
            result.insert(QStringLiteral("brightness"), std::round(brightness / measuredFrames * 1e4) / 1e4);
            result.insert(QStringLiteral("motion"), std::round(motion / measuredFrames * 1e4) / 1e4);
            result.insert(QStringLiteral("jumps"), std::round(jumps / seconds * 10) / 10);
        }

        out.write(QJsonDocument(result).toJson(QJsonDocument::Compact) + '\n');
        out.flush();
        ++done;
        if (done % 100 == 0)
            qCInfo(lcCheck, "%d checked, %.1f s each", done, total.elapsed() / 1000.0 / done);
    }

    projectm_destroy(projectM);
    qCInfo(lcCheck, "%d checked in %lld s", done, qlonglong(total.elapsed() / 1000));
    return 0;
}
