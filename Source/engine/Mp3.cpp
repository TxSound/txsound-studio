#include "Mp3.h"

#if TXS_FFMPEG

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
}

namespace txs::Mp3
{
namespace
{
template <typename T, void (*f) (T**)> struct Free { void operator() (T* p) const { f (&p); } };
void closeInput (AVFormatContext** c)       { avformat_close_input (c); }
void freeOutput (AVFormatContext** c)       { avformat_free_context (*c); *c = nullptr; }
using Input  = std::unique_ptr<AVFormatContext, Free<AVFormatContext, closeInput>>;
using Output = std::unique_ptr<AVFormatContext, Free<AVFormatContext, freeOutput>>;
using Codec  = std::unique_ptr<AVCodecContext, Free<AVCodecContext, avcodec_free_context>>;
using Frame  = std::unique_ptr<AVFrame, Free<AVFrame, av_frame_free>>;
using Packet = std::unique_ptr<AVPacket, Free<AVPacket, av_packet_free>>;

struct Writer : juce::AudioFormatWriter
{
    Writer (juce::OutputStream* s, double rate, int channels) : AudioFormatWriter (s, "MP3", rate, (unsigned int) channels, 32)
    {
        usesFloatingPointData = true;
    }

    ~Writer() override
    {
        if (open)
        {
            encode (used > 0);          // lo que queda, que puede ser menos de un bloque
            drain (true);
            av_write_trailer (format.get());
            avio_flush (io);
        }

        format.reset();

        if (io != nullptr)
        {
            av_freep (&io->buffer);
            avio_context_free (&io);
        }
    }

    bool begin (int kbps)
    {
        const auto* e = avcodec_find_encoder_by_name ("libmp3lame");
        AVFormatContext* f = nullptr;

        if (e == nullptr || avformat_alloc_output_context2 (&f, nullptr, "mp3", nullptr) < 0)
            return false;

        format.reset (f);
        codec.reset (avcodec_alloc_context3 (e));
        codec->sample_fmt = AV_SAMPLE_FMT_FLTP;
        codec->sample_rate = juce::roundToInt (sampleRate);
        codec->bit_rate = (juce::int64) kbps * 1000;
        codec->time_base = { 1, codec->sample_rate };
        codec->compression_level = 2;
        av_channel_layout_default (&codec->ch_layout, (int) numChannels);

        if (avcodec_open2 (codec.get(), e, nullptr) < 0)
            return false;

        auto* stream = avformat_new_stream (f, nullptr);

        if (stream == nullptr || avcodec_parameters_from_context (stream->codecpar, codec.get()) < 0)
            return false;

        stream->time_base = codec->time_base;
        constexpr int size = 32768;
        io = avio_alloc_context ((unsigned char*) av_malloc (size), size, 1, this, nullptr, onWrite, onSeek);
        f->pb = io;

        frame.reset (av_frame_alloc());
        packet.reset (av_packet_alloc());
        frame->format = codec->sample_fmt;
        frame->sample_rate = codec->sample_rate;
        frame->nb_samples = codec->frame_size;
        av_channel_layout_copy (&frame->ch_layout, &codec->ch_layout);

        if (av_frame_get_buffer (frame.get(), 0) < 0 || avformat_write_header (f, nullptr) < 0)
            return false;

        open = true;
        return true;
    }

    bool write (const int** samples, int num) override
    {
        for (int done = 0; done < num;)
        {
            const int n = juce::jmin (num - done, codec->frame_size - used);

            for (int c = 0; c < (int) numChannels; ++c)
                std::memcpy ((float*) frame->data[c] + used, (const float*) (samples[c] != nullptr ? samples[c] : samples[0]) + done, (size_t) n * sizeof (float));

            used += n;
            done += n;

            if (used == codec->frame_size && ! encode (true))
                return false;
        }

        return ! failed;
    }

    void letGo()            { output = nullptr; }

private:
    bool encode (bool any)
    {
        if (! any)
            return true;

        frame->nb_samples = used;
        frame->pts = position;
        position += used;
        used = 0;
        failed = avcodec_send_frame (codec.get(), frame.get()) < 0 || failed;
        drain (false);
        frame->nb_samples = codec->frame_size;
        failed = av_frame_make_writable (frame.get()) < 0 || failed;
        return ! failed;
    }

    void drain (bool end)
    {
        if (end)
            avcodec_send_frame (codec.get(), nullptr);

        while (avcodec_receive_packet (codec.get(), packet.get()) >= 0)
        {
            packet->stream_index = 0;
            av_packet_rescale_ts (packet.get(), codec->time_base, format->streams[0]->time_base);
            failed = av_write_frame (format.get(), packet.get()) < 0 || failed;
            av_packet_unref (packet.get());
        }
    }

    static int onWrite (void* p, const uint8_t* data, int size)
    {
        auto& w = *static_cast<Writer*> (p);

        if (! w.output->write (data, (size_t) size))
        {
            w.failed = true;
            return AVERROR (EIO);
        }

        return size;
    }

    static int64_t onSeek (void* p, int64_t to, int whence)
    {
        auto& o = *static_cast<Writer*> (p)->output;

        if (whence != SEEK_SET || ! o.setPosition (to))         // solo hace falta para volver a la cabecera
            return AVERROR (EINVAL);

        return to;
    }

    Output format;
    Codec codec;
    Frame frame;
    Packet packet;
    AVIOContext* io = nullptr;
    int used = 0;
    juce::int64 position = 0;
    bool open = false, failed = false;
};
} // namespace

bool available()
{
    static const bool yes = avcodec_find_encoder_by_name ("libmp3lame") != nullptr;
    return yes;
}

std::unique_ptr<juce::AudioFormatWriter> createWriter (juce::OutputStream* out, double rate, int channels, int kbps)
{
    if (out == nullptr || channels < 1 || channels > 2)
        return {};

    auto w = std::make_unique<Writer> (out, rate, channels);

    if (! w->begin (kbps))
    {
        w->letGo();
        return {};
    }

    return w;
}

bool decode (const juce::File& file, const std::function<void (double, int)>& start, const std::function<void (juce::AudioBuffer<float>&, int)>& block)
{
    AVFormatContext* f = nullptr;

    if (avformat_open_input (&f, file.getFullPathName().toRawUTF8(), nullptr, nullptr) < 0)
        return false;

    Input input (f);

    if (avformat_find_stream_info (f, nullptr) < 0)
        return false;

    const int index = av_find_best_stream (f, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    const auto* d = avcodec_find_decoder_by_name ("mp3float");      // el normal puede ser de enteros, que recorta

    if (index < 0 || d == nullptr || f->streams[index]->codecpar->codec_id != AV_CODEC_ID_MP3)
        return false;

    Codec codec (avcodec_alloc_context3 (d));
    avcodec_parameters_to_context (codec.get(), f->streams[index]->codecpar);
    codec->pkt_timebase = f->streams[index]->time_base;

    if (avcodec_open2 (codec.get(), d, nullptr) < 0)
        return false;

    Frame frame (av_frame_alloc());
    Packet packet (av_packet_alloc());
    juce::AudioBuffer<float> buffer;
    bool started = false;

    auto receive = [&]
    {
        while (avcodec_receive_frame (codec.get(), frame.get()) >= 0)
        {
            const int chans = juce::jmin (2, frame->ch_layout.nb_channels);

            if (frame->format != AV_SAMPLE_FMT_FLTP || chans < 1)
                return false;

            if (! started)
            {
                started = true;
                buffer.setSize (chans, 4096);
                start (frame->sample_rate, chans);
            }

            for (int pos = 0; pos < frame->nb_samples;)
            {
                const int n = juce::jmin (4096, frame->nb_samples - pos);

                for (int c = 0; c < buffer.getNumChannels(); ++c)
                    buffer.copyFrom (c, 0, (const float*) frame->data[juce::jmin (c, chans - 1)] + pos, n);

                block (buffer, n);
                pos += n;
            }
        }

        return true;
    };

    while (av_read_frame (f, packet.get()) >= 0)
    {
        if (packet->stream_index == index)
            avcodec_send_packet (codec.get(), packet.get());

        av_packet_unref (packet.get());

        if (! receive())
            return false;
    }

    avcodec_send_packet (codec.get(), nullptr);
    return receive() && started;
}
} // namespace txs::Mp3

#else

namespace txs::Mp3
{
bool available()                                                                                                    { return false; }
std::unique_ptr<juce::AudioFormatWriter> createWriter (juce::OutputStream*, double, int, int)                       { return {}; }
bool decode (const juce::File&, const std::function<void (double, int)>&, const std::function<void (juce::AudioBuffer<float>&, int)>&)      { return false; }
} // namespace txs::Mp3

#endif
