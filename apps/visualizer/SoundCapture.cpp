#include "SoundCapture.h"

#include <QLoggingCategory>
#include <QMetaObject>

#include <pulse/pulseaudio.h>

#include <algorithm>
#include <cstddef>
#include <cstring>

Q_LOGGING_CATEGORY(lcSound, "visualizer.sound")

namespace {

// A second of sound is kept for the views to read.
constexpr size_t MaxBuffered = size_t(SoundCapture::SampleRate) * SoundCapture::Channels;

// 10 ms per read. Without it PulseAudio delivers in chunks of about two seconds (parec's
// default), far too late for a picture.
constexpr uint32_t FragmentBytes = SoundCapture::SampleRate / 100 * SoundCapture::Channels * sizeof(float);

} // namespace

SoundCapture::SoundCapture(QObject *parent)
    : QObject(parent)
{
    m_loop = pa_threaded_mainloop_new();
    m_context = pa_context_new(pa_threaded_mainloop_get_api(m_loop), "visualizer");
    pa_context_set_state_callback(m_context, &SoundCapture::contextState, this);
    // NOAUTOSPAWN: PipeWire is the server; never start a PulseAudio of our own.
    if (pa_context_connect(m_context, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0)
        qCWarning(lcSound) << "can't connect:" << pa_strerror(pa_context_errno(m_context));
    pa_threaded_mainloop_start(m_loop);
}

SoundCapture::~SoundCapture()
{
    pa_threaded_mainloop_stop(m_loop);
    if (m_stream) {
        pa_stream_disconnect(m_stream);
        pa_stream_unref(m_stream);
    }
    pa_context_disconnect(m_context);
    pa_context_unref(m_context);
    pa_threaded_mainloop_free(m_loop);
}

void SoundCapture::read(quint64 &cursor, std::vector<float> &samples)
{
    samples.clear();
    std::lock_guard lock(m_mutex);
    const quint64 start = m_received - m_buffer.size();
    const quint64 from = std::max(cursor, start);
    if (from < m_received)
        samples.assign(m_buffer.begin() + std::ptrdiff_t(from - start), m_buffer.end());
    cursor = m_received;
}

// In the stream's thread.
void SoundCapture::contextState(pa_context *context, void *self)
{
    switch (pa_context_get_state(context)) {
    case PA_CONTEXT_READY:
        static_cast<SoundCapture *>(self)->connectStream();
        break;
    case PA_CONTEXT_FAILED:
        qCWarning(lcSound) << "connection failed:" << pa_strerror(pa_context_errno(context));
        break;
    default:
        break;
    }
}

void SoundCapture::connectStream()
{
    const pa_sample_spec spec{PA_SAMPLE_FLOAT32NE, SampleRate, Channels};
    m_stream = pa_stream_new(m_context, "visualizer", &spec, nullptr);
    pa_stream_set_state_callback(m_stream, &SoundCapture::streamState, this);
    pa_stream_set_read_callback(m_stream, &SoundCapture::streamRead, this);
    pa_buffer_attr attributes;
    std::memset(&attributes, 0xff, sizeof(attributes)); // (uint32_t)-1: the server's choice
    attributes.fragsize = FragmentBytes;
    // The default sink's monitor, following the default sink when it changes.
    if (pa_stream_connect_record(m_stream, "@DEFAULT_MONITOR@", &attributes, PA_STREAM_ADJUST_LATENCY) < 0)
        qCWarning(lcSound) << "can't record:" << pa_strerror(pa_context_errno(m_context));
}

void SoundCapture::streamState(pa_stream *stream, void *self)
{
    auto *capture = static_cast<SoundCapture *>(self);
    const pa_stream_state_t state = pa_stream_get_state(stream);
    if (state == PA_STREAM_READY)
        qCInfo(lcSound) << "recording from" << pa_stream_get_device_name(stream);
    else if (state == PA_STREAM_FAILED)
        qCWarning(lcSound) << "stream failed:" << pa_strerror(pa_context_errno(pa_stream_get_context(stream)));
    const bool active = state == PA_STREAM_READY;
    QMetaObject::invokeMethod(capture, [capture, active] { capture->setActive(active); }, Qt::QueuedConnection);
}

void SoundCapture::streamRead(pa_stream *stream, size_t, void *self)
{
    auto *capture = static_cast<SoundCapture *>(self);
    const void *data = nullptr;
    size_t bytes = 0;
    while (pa_stream_readable_size(stream) > 0) {
        if (pa_stream_peek(stream, &data, &bytes) < 0 || bytes == 0)
            return;
        // data is null for a hole in the stream: nothing to keep, but it must be dropped.
        if (data) {
            const auto *samples = static_cast<const float *>(data);
            const size_t count = bytes / sizeof(float);
            std::lock_guard lock(capture->m_mutex);
            auto &buffer = capture->m_buffer;
            buffer.insert(buffer.end(), samples, samples + count);
            capture->m_received += count;
            if (buffer.size() > MaxBuffered)
                buffer.erase(buffer.begin(), buffer.begin() + std::ptrdiff_t(buffer.size() - MaxBuffered));
        }
        pa_stream_drop(stream);
    }
}

void SoundCapture::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
}
