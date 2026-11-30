#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

#include <mutex>
#include <vector>

struct pa_context;
struct pa_stream;
struct pa_threaded_mainloop;

// What the machine plays, as it goes out: a PulseAudio record stream on the default sink's
// monitor (@DEFAULT_MONITOR@), which PipeWire serves. Float, stereo, 48 kHz.
//
// The stream's thread keeps the last second in a buffer. Each view's renderer reads what is
// new to it once a frame (read(), with a cursor of its own) and hands it to its libprojectM,
// so any number of views follow the same sound.
class SoundCapture : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // The stream is recording.
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)

public:
    static constexpr int Channels = 2;
    static constexpr int SampleRate = 48000;

    explicit SoundCapture(QObject *parent = nullptr);
    ~SoundCapture() override;

    bool active() const { return m_active; }

    // Any thread: what has arrived since `cursor` into `samples` (interleaved, Channels per
    // frame), replacing what was there, and moves `cursor` past it. A cursor starts at 0; one
    // that fell behind by more than the buffer gets the last second.
    void read(quint64 &cursor, std::vector<float> &samples);

signals:
    void activeChanged();

private:
    static void contextState(pa_context *context, void *self);
    static void streamState(pa_stream *stream, void *self);
    static void streamRead(pa_stream *stream, size_t bytes, void *self);
    void connectStream();
    void setActive(bool active);

    pa_threaded_mainloop *m_loop = nullptr;
    pa_context *m_context = nullptr;
    pa_stream *m_stream = nullptr;
    bool m_active = false;

    std::mutex m_mutex;
    std::vector<float> m_buffer;
    // Samples ever received: the end of m_buffer.
    quint64 m_received = 0;
};
