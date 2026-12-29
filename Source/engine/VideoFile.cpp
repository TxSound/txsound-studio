#include "VideoFile.h"

#if TXS_FFMPEG

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace txs::VideoFile
{
namespace
{
    template <typename T, void (*f) (T**)> struct Free { void operator() (T* p) const { f (&p); } };
    void closeInput (AVFormatContext** c)       { avformat_close_input (c); }
    using Format = std::unique_ptr<AVFormatContext, Free<AVFormatContext, closeInput>>;
    using Codec  = std::unique_ptr<AVCodecContext, Free<AVCodecContext, avcodec_free_context>>;
    using Frame  = std::unique_ptr<AVFrame, Free<AVFrame, av_frame_free>>;
    using Packet = std::unique_ptr<AVPacket, Free<AVPacket, av_packet_free>>;
    using Scaler = std::unique_ptr<SwsContext, Free<SwsContext, sws_free_context>>;
    using Resampler = std::unique_ptr<SwrContext, Free<SwrContext, swr_free>>;

    juce::String reason (int e)
    {
        char t[AV_ERROR_MAX_STRING_SIZE] {};
        av_strerror (e, t, sizeof (t));
        return juce::String::fromUTF8 (t);
    }

    Format openFormat (const juce::File& f, juce::String& error)
    {
        AVFormatContext* c = nullptr;

        if (const int e = avformat_open_input (&c, f.getFullPathName().toRawUTF8(), nullptr, nullptr); e < 0)
        {
            error = reason (e);
            return {};
        }

        Format r (c);

        if (const int e = avformat_find_stream_info (c, nullptr); e < 0)
        {
            error = reason (e);
            return {};
        }

        return r;
    }

    Codec openDecoder (const AVStream& s, juce::String& error)
    {
        const auto* d = avcodec_find_decoder (s.codecpar->codec_id);
        Codec c (d != nullptr ? avcodec_alloc_context3 (d) : nullptr);

        if (c == nullptr)
        {
            error = juce::String (u8"No hay descodificador para ") + avcodec_get_name (s.codecpar->codec_id);
            return {};
        }

        avcodec_parameters_to_context (c.get(), s.codecpar);
        c->pkt_timebase = s.time_base;
        c->thread_count = juce::jlimit (1, 8, juce::SystemStats::getNumCpus() - 2);

        if (const int e = avcodec_open2 (c.get(), d, nullptr); e < 0)
        {
            error = reason (e);
            return {};
        }

        return c;
    }

    int bestVideo (AVFormatContext& f)
    {
        const int i = av_find_best_stream (&f, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        return i >= 0 && (f.streams[i]->disposition & AV_DISPOSITION_ATTACHED_PIC) == 0 ? i : -1;      // la caratula de un MP3 no es un video
    }

    juce::String startTimecode (const AVFormatContext& f)
    {
        auto from = [] (const AVDictionary* d) -> juce::String
        {
            auto* e = av_dict_get (d, "timecode", nullptr, 0);
            return e != nullptr ? juce::String::fromUTF8 (e->value) : juce::String();
        };

        for (unsigned i = 0; i < f.nb_streams; ++i)
            if (auto t = from (f.streams[i]->metadata); t.isNotEmpty())
                return t;

        return from (f.metadata);
    }

    /** Descodifica en orden y da el cuadro que toca en cada numero, tambien si el archivo tiene velocidad variable. */
    class Decoder
    {
    public:
        bool open (const juce::File& f, juce::String& error)
        {
            format = openFormat (f, error);
            if (format == nullptr) return false;

            index = bestVideo (*format);
            if (index < 0) { error = juce::String (u8"El archivo no tiene imagen"); return false; }

            for (unsigned i = 0; i < format->nb_streams; ++i)
                if ((int) i != index)
                    format->streams[i]->discard = AVDISCARD_ALL;

            auto& s = stream();
            codec = openDecoder (s, error);
            if (codec == nullptr) return false;

            rate = s.avg_frame_rate.num > 0 && s.avg_frame_rate.den > 0 ? s.avg_frame_rate : s.r_frame_rate;
            if (rate.num <= 0 || rate.den <= 0) rate = { 25, 1 };

            // 23,98 / 29,97 / 59,94 medidos a ojo por el contenedor: al valor exacto
            for (AVRational r : { AVRational { 24000, 1001 }, { 24, 1 }, { 25, 1 }, { 30000, 1001 }, { 30, 1 }, { 48, 1 }, { 50, 1 }, { 60000, 1001 }, { 60, 1 } })
                if (std::abs (av_q2d (rate) / av_q2d (r) - 1.0) < 0.0002) rate = r;

            origin = s.start_time != AV_NOPTS_VALUE ? s.start_time : 0;
            frames = s.nb_frames;

            if (frames <= 0 || s.avg_frame_rate.num <= 0)
            {
                const double seconds = s.duration > 0 ? (double) s.duration * av_q2d (s.time_base)
                                                      : format->duration > 0 ? (double) format->duration / AV_TIME_BASE : 0.0;
                frames = (std::int64_t) std::llround (seconds * av_q2d (rate));
            }

            packet.reset (av_packet_alloc());
            current.reset (av_frame_alloc());
            next.reset (av_frame_alloc());
            return frames > 0 || (error = juce::String (u8"No se sabe cuánto dura el vídeo"), false);
        }

        AVStream& stream() const        { return *format->streams[index]; }

        /** El cuadro que se ve en «wanted»; nullptr si no se puede leer. Vale hasta la siguiente llamada. */
        const AVFrame* frame (std::int64_t wanted)
        {
            const bool near = currentIndex >= 0 && wanted >= currentIndex && wanted - currentIndex <= 60;

            if (! near && ! seek (wanted))
                return nullptr;

            while (nextIndex <= wanted)
                if (! advance())
                    break;

            return currentIndex >= 0 ? current.get() : nullptr;
        }

        Format format;
        AVRational rate { 25, 1 };
        std::int64_t frames = 0, origin = 0;

    private:
        static constexpr std::int64_t none = -1, end = std::numeric_limits<std::int64_t>::max();

        std::int64_t toTime (std::int64_t i) const      { return origin + av_rescale_q (i, av_inv_q (rate), stream().time_base); }

        bool seek (std::int64_t wanted)
        {
            // Algunos archivos caen en el cuadro clave siguiente: entonces, desde mas atras
            for (int back : { 0, 1, 4, 15 })
            {
                const auto target = juce::jmax<std::int64_t> (0, wanted - (std::int64_t) (back * av_q2d (rate)));
                if (av_seek_frame (format.get(), index, toTime (target), AVSEEK_FLAG_BACKWARD) < 0
                     && av_seek_frame (format.get(), -1, format->start_time != AV_NOPTS_VALUE ? format->start_time : 0, AVSEEK_FLAG_BACKWARD) < 0)
                    return false;

                avcodec_flush_buffers (codec.get());
                draining = false;
                currentIndex = none;
                nextIndex = none;

                if (! decodeNext()) continue;
                advance();
                if (currentIndex <= wanted || target == 0) return true;
            }

            return currentIndex >= 0;
        }

        /** next pasa a current y se lee otro. */
        bool advance()
        {
            if (nextIndex == end) return false;
            std::swap (current, next);
            currentIndex = nextIndex;
            if (! decodeNext()) nextIndex = end;
            return true;
        }

        bool decodeNext()
        {
            for (;;)
            {
                const int e = avcodec_receive_frame (codec.get(), next.get());

                if (e >= 0)
                {
                    auto t = next->best_effort_timestamp;
                    if (t == AV_NOPTS_VALUE) nextIndex = juce::jmax<std::int64_t> (0, currentIndex + 1);
                    else nextIndex = av_rescale_q (t - origin, stream().time_base, av_inv_q (rate));
                    return true;
                }

                if (e != AVERROR (EAGAIN) || draining) return false;

                for (;;)
                {
                    av_packet_unref (packet.get());

                    if (av_read_frame (format.get(), packet.get()) < 0)
                    {
                        draining = true;
                        avcodec_send_packet (codec.get(), nullptr);
                        break;
                    }

                    if (packet->stream_index == index)
                    {
                        avcodec_send_packet (codec.get(), packet.get());        // uno danado se salta
                        break;
                    }
                }
            }
        }

        int index = -1;
        Codec codec;
        Packet packet;
        Frame current, next;
        std::int64_t currentIndex = none, nextIndex = none;
        bool draining = false;
    };

    /** Reduce y convierte a otro formato de pixel, con la matriz de color que toque. */
    bool convert (Scaler& scaler, const AVFrame& in, AVFrame& out, int width, int height, AVPixelFormat format)
    {
        if (scaler == nullptr)
        {
            scaler.reset (sws_alloc_context());
            scaler->flags = SWS_BILINEAR | SWS_ACCURATE_RND;
            scaler->threads = juce::jlimit (1, 4, juce::SystemStats::getNumCpus() / 2);
        }

        if (out.data[0] == nullptr)
        {
            out.width = width;
            out.height = height;
            out.format = format;
            const bool rgb = format == AV_PIX_FMT_BGRA;
            out.colorspace = rgb ? AVCOL_SPC_RGB : AVCOL_SPC_BT709;
            out.color_range = rgb ? AVCOL_RANGE_JPEG : AVCOL_RANGE_MPEG;
            if (av_frame_get_buffer (&out, 0) < 0) return false;
        }

        Frame source (av_frame_clone (&in));
        if (source->colorspace == AVCOL_SPC_UNSPECIFIED)
            source->colorspace = in.height >= 720 ? AVCOL_SPC_BT709 : AVCOL_SPC_SMPTE170M;
        return sws_scale_frame (scaler.get(), &out, source.get()) >= 0;
    }

    //==========================================================================
    class FileSource : public Video::Source
    {
    public:
        bool open (const juce::File& f, juce::String& error, int maxWidth, int maxHeight)
        {
            if (! decoder.open (f, error)) return false;

            const auto& s = decoder.stream();
            const auto* p = s.codecpar;

            for (int i = 0; i < p->nb_coded_side_data; ++i)
                if (p->coded_side_data[i].type == AV_PKT_DATA_DISPLAYMATRIX && p->coded_side_data[i].size >= 9 * sizeof (std::int32_t))
                    turns = (int) std::lround (-av_display_rotation_get (reinterpret_cast<const std::int32_t*> (p->coded_side_data[i].data)) / 90.0) & 3;

            const auto sar = p->sample_aspect_ratio.num > 0 && p->sample_aspect_ratio.den > 0 ? av_q2d (p->sample_aspect_ratio) : 1.0;
            const double w = p->width * sar, h = p->height;
            const bool sideways = (turns & 1) != 0;
            const double scale = juce::jmin (1.0, (sideways ? maxHeight : maxWidth) / w, (sideways ? maxWidth : maxHeight) / h);
            width = juce::jmax (2, juce::roundToInt (w * scale));
            height = juce::jmax (2, juce::roundToInt (h * scale));

            data.width = sideways ? height : width;
            data.height = sideways ? width : height;
            data.fpsNum = decoder.rate.num;
            data.fpsDen = decoder.rate.den;
            data.frames = decoder.frames;
            const auto* d = avcodec_descriptor_get (p->codec_id);
            data.codec = d != nullptr && d->long_name != nullptr ? juce::String::fromUTF8 (d->long_name) : juce::String (avcodec_get_name (p->codec_id));
            data.intra = d != nullptr && (d->props & AV_CODEC_PROP_INTRA_ONLY) != 0;
            data.startTc = startTimecode (*decoder.format);

            for (unsigned i = 0; i < decoder.format->nb_streams; ++i)
                if (decoder.format->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO)
                    data.audioChannels += decoder.format->streams[i]->codecpar->ch_layout.nb_channels;

            converted.reset (av_frame_alloc());
            return true;
        }

        const Video::Info& info() const override        { return data; }

        juce::Image frame (std::int64_t i) override
        {
            const auto* f = decoder.frame (i);
            if (f == nullptr || ! convert (scaler, *f, *converted, width, height, AV_PIX_FMT_BGRA)) return {};

            juce::Image image (juce::Image::ARGB, data.width, data.height, false, juce::SoftwareImageType());
            juce::Image::BitmapData to (image, juce::Image::BitmapData::writeOnly);

            for (int y = 0; y < data.height; ++y)
            {
                auto* line = reinterpret_cast<std::uint32_t*> (to.getLinePointer (y));

                if (turns == 0)
                {
                    std::memcpy (line, converted->data[0] + y * converted->linesize[0], (size_t) width * 4);
                    continue;
                }

                for (int x = 0; x < data.width; ++x)
                {
                    const int sx = turns == 1 ? y : turns == 2 ? width - 1 - x : width - 1 - y;
                    const int sy = turns == 1 ? height - 1 - x : turns == 2 ? height - 1 - y : x;
                    line[x] = reinterpret_cast<const std::uint32_t*> (converted->data[0] + sy * converted->linesize[0])[sx];
                }
            }

            return image;
        }

    private:
        Decoder decoder;
        Video::Info data;
        Scaler scaler;
        Frame converted;
        int width = 0, height = 0, turns = 0;           // cuartos de vuelta a la derecha (videos de movil)
    };

    //==========================================================================
    /** Un WAV: uno o dos canales, de una pista de audio o de dos mono. */
    struct AudioOut
    {
        juce::File file;
        std::unique_ptr<juce::AudioFormatWriter> writer;
        std::vector<std::vector<float>> pending;        // por canal, sin escribir todavia

        bool flush (bool last)
        {
            size_t n = last ? 0 : std::numeric_limits<size_t>::max();
            for (auto& c : pending) n = last ? juce::jmax (n, c.size()) : juce::jmin (n, c.size());
            if (n == 0 || (! last && n < 4096)) return true;
            std::vector<const float*> p;
            for (auto& c : pending) { if (c.size() < n) c.resize (n, 0.0f); p.push_back (c.data()); }
            const bool ok = writer->writeFromFloatArrays (p.data(), (int) p.size(), (int) n);
            for (auto& c : pending) c.erase (c.begin(), c.begin() + (std::ptrdiff_t) n);
            return ok;
        }
    };

    struct AudioIn
    {
        int stream = -1, out = -1, channel = 0, channels = 1;
        Codec codec;
        Resampler resampler;
        std::int64_t skip = 0;                          // muestras anteriores al primer cuadro
        bool started = false;
    };
}

//==============================================================================
juce::String wildcard()
{
    return "*.mov;*.mp4;*.m4v;*.mxf;*.mkv;*.avi;*.mpg;*.mpeg;*.m2v;*.ts;*.mts;*.m2ts;*.webm;*.wmv;*.dv";
}

bool isVideo (const juce::File& f)
{
    return f.hasFileExtension (wildcard().removeCharacters ("*."));
}

std::unique_ptr<Video::Source> open (const juce::File& f, juce::String& error, int maxWidth, int maxHeight)
{
    auto s = std::make_unique<FileSource>();
    if (! s->open (f, error, maxWidth, maxHeight)) return {};
    return s;
}

juce::Result extractAudio (const juce::File& video, const juce::File& folder, juce::Array<juce::File>& created, const Progress& progress)
{
    juce::String error;
    auto format = openFormat (video, error);
    if (format == nullptr) return juce::Result::fail (error);

    const int v = bestVideo (*format);
    const double zero = v >= 0 && format->streams[v]->start_time != AV_NOPTS_VALUE ? (double) format->streams[v]->start_time * av_q2d (format->streams[v]->time_base) : 0.0;

    std::vector<AudioIn> ins;
    std::vector<AudioOut> outs;
    int waiting = -1;                                   // salida con L puesta que espera otra mono para R

    for (unsigned i = 0; i < format->nb_streams; ++i)
    {
        auto& s = *format->streams[i];
        s.discard = AVDISCARD_ALL;
        if (s.codecpar->codec_type != AVMEDIA_TYPE_AUDIO) continue;

        AudioIn in;
        in.stream = (int) i;
        in.codec = openDecoder (s, error);
        if (in.codec == nullptr) continue;              // las demas pueden valer
        s.discard = AVDISCARD_DEFAULT;
        const int channels = s.codecpar->ch_layout.nb_channels, rate = s.codecpar->sample_rate;
        in.channels = channels == 1 ? 1 : 2;

        if (channels == 1 && waiting >= 0
             && format->streams[ins.back().stream]->codecpar->sample_rate == rate)
        {
            in.out = waiting;
            in.channel = 1;
            outs[(size_t) waiting].pending.resize (2);
            waiting = -1;
        }
        else
        {
            in.out = (int) outs.size();
            outs.emplace_back();
            outs.back().pending.resize ((size_t) in.channels);
            waiting = channels == 1 ? in.out : -1;
        }

        AVChannelLayout layout;
        av_channel_layout_default (&layout, in.channels);
        AVChannelLayout from {};
        if (in.codec->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) av_channel_layout_default (&from, channels);
        else av_channel_layout_copy (&from, &in.codec->ch_layout);
        SwrContext* swr = nullptr;
        swr_alloc_set_opts2 (&swr, &layout, AV_SAMPLE_FMT_FLTP, rate, &from, in.codec->sample_fmt, rate, 0, nullptr);
        in.resampler.reset (swr);
        av_channel_layout_uninit (&from);
        if (swr == nullptr || swr_init (swr) < 0) return juce::Result::fail (u8"No se puede leer el audio del vídeo");
        ins.push_back (std::move (in));
    }

    if (ins.empty()) return juce::Result::ok();

    if (! folder.createDirectory()) return juce::Result::fail (u8"No se puede escribir en la carpeta de la sesión");
    juce::WavAudioFormat wav;

    for (size_t k = 0; k < outs.size(); ++k)
    {
        auto& o = outs[k];
        int rate = 48000;
        for (auto& in : ins) if (in.out == (int) k) rate = format->streams[in.stream]->codecpar->sample_rate;
        o.file = folder.getNonexistentChildFile (video.getFileNameWithoutExtension() + (outs.size() > 1 ? " A" + juce::String ((int) k + 1) : juce::String()), ".wav");
        std::unique_ptr<juce::OutputStream> stream = o.file.createOutputStream();
        if (stream == nullptr) return juce::Result::fail (juce::String (u8"No se puede escribir ") + o.file.getFileName());
        o.writer.reset (wav.createWriterFor (stream.release(), rate, (unsigned) o.pending.size(), 24, {}, 0));
        if (o.writer == nullptr) return juce::Result::fail (juce::String (u8"No se puede escribir ") + o.file.getFileName());
    }

    auto abandon = [&] (const juce::String& why)
    {
        for (auto& o : outs) { o.writer.reset(); o.file.deleteFile(); }
        return juce::Result::fail (why);
    };

    Packet packet (av_packet_alloc());
    Frame frame (av_frame_alloc());
    const double length = format->duration > 0 ? (double) format->duration / AV_TIME_BASE : 0.0;
    int count = 0;

    auto receive = [&] (AudioIn& in) -> bool
    {
        while (avcodec_receive_frame (in.codec.get(), frame.get()) >= 0)
        {
            const int rate = in.codec->sample_rate;
            auto& pending = outs[(size_t) in.out].pending;

            if (! in.started)
            {
                in.started = true;
                const double at = frame->best_effort_timestamp != AV_NOPTS_VALUE ? (double) frame->best_effort_timestamp * av_q2d (format->streams[in.stream]->time_base) : zero;
                const auto offset = (std::int64_t) std::llround ((at - zero) * rate);

                // El audio empieza despues que la imagen: silencio delante. Antes: se quita
                if (offset > 0) for (int c = 0; c < in.channels; ++c) pending[(size_t) (in.channel + c)].assign ((size_t) offset, 0.0f);
                else in.skip = -offset;
            }

            std::vector<float> data[2];
            std::uint8_t* planes[2] {};
            const int room = swr_get_out_samples (in.resampler.get(), frame->nb_samples);
            for (int c = 0; c < in.channels; ++c) { data[c].resize ((size_t) juce::jmax (1, room)); planes[c] = reinterpret_cast<std::uint8_t*> (data[c].data()); }
            const int n = swr_convert (in.resampler.get(), planes, room, const_cast<const std::uint8_t**> (frame->extended_data), frame->nb_samples);
            if (n <= 0) continue;
            const auto drop = juce::jmin<std::int64_t> (in.skip, n);
            in.skip -= drop;
            for (int c = 0; c < in.channels; ++c)
                pending[(size_t) (in.channel + c)].insert (pending[(size_t) (in.channel + c)].end(), data[c].begin() + (std::ptrdiff_t) drop, data[c].begin() + n);
        }

        return outs[(size_t) in.out].flush (false);
    };

    while (av_read_frame (format.get(), packet.get()) >= 0)
    {
        for (auto& in : ins)
            if (in.stream == packet->stream_index)
            {
                avcodec_send_packet (in.codec.get(), packet.get());
                if (! receive (in)) return abandon (u8"No se puede escribir: ¿disco lleno?");
                break;
            }

        if (++count % 200 == 0 && progress != nullptr && packet->pts != AV_NOPTS_VALUE && length > 0)
            if (! progress (juce::jlimit (0.0, 1.0, (double) packet->pts * av_q2d (format->streams[packet->stream_index]->time_base) / length)))
                return abandon ("cancelado");

        av_packet_unref (packet.get());
    }

    for (auto& in : ins)
    {
        avcodec_send_packet (in.codec.get(), nullptr);
        if (! receive (in)) return abandon (u8"No se puede escribir: ¿disco lleno?");
    }

    for (auto& o : outs)
    {
        if (! o.flush (true)) return abandon (u8"No se puede escribir: ¿disco lleno?");
        o.writer.reset();
        created.add (o.file);
    }

    return juce::Result::ok();
}

//==============================================================================
juce::Result convertToIntra (const juce::File& video, const juce::File& destination, const Progress& progress, int fpsNum, int fpsDen)
{
    juce::String error;
    Decoder decoder;
    if (! decoder.open (video, error)) return juce::Result::fail (error);

    const bool otherRate = fpsNum > 0 && fpsDen > 0 && av_cmp_q (decoder.rate, AVRational { fpsNum, fpsDen }) != 0;
    const AVRational rate = otherRate ? AVRational { fpsNum, fpsDen } : decoder.rate;
    const std::int64_t frames = otherRate ? juce::jmax ((std::int64_t) 1, av_rescale_q_rnd (decoder.frames, av_inv_q (decoder.rate), av_inv_q (rate), AV_ROUND_NEAR_INF)) : decoder.frames;

    const auto* p = decoder.stream().codecpar;
    const auto* encoder = avcodec_find_encoder_by_name ("dnxhd");
    if (encoder == nullptr) return juce::Result::fail (u8"FFmpeg no trae el codificador DNxHR");

    // Como mucho 1920 x 1080 (pares), con la forma del pixel y el giro del original
    const double scale = juce::jmin (1.0, 1920.0 / juce::jmax (p->width, p->height), 1080.0 / juce::jmin (p->width, p->height));
    const int width = juce::jmax (256, juce::roundToInt (p->width * scale) & ~1), height = juce::jmax (120, juce::roundToInt (p->height * scale) & ~1);

    AVFormatContext* raw = nullptr;
    avformat_alloc_output_context2 (&raw, nullptr, "mov", destination.getFullPathName().toRawUTF8());
    if (raw == nullptr) return juce::Result::fail (u8"No se puede crear el vídeo");
    std::unique_ptr<AVFormatContext, void (*) (AVFormatContext*)> out (raw, [] (AVFormatContext* c) { if (c->pb != nullptr) avio_closep (&c->pb); avformat_free_context (c); });

    auto* stream = avformat_new_stream (out.get(), nullptr);
    Codec codec (avcodec_alloc_context3 (encoder));
    codec->width = width;
    codec->height = height;
    codec->pix_fmt = AV_PIX_FMT_YUV422P;
    codec->time_base = av_inv_q (rate);
    codec->framerate = rate;
    codec->sample_aspect_ratio = p->sample_aspect_ratio;
    codec->colorspace = AVCOL_SPC_BT709;
    codec->color_primaries = AVCOL_PRI_BT709;
    codec->color_trc = AVCOL_TRC_BT709;
    codec->color_range = AVCOL_RANGE_MPEG;
    codec->thread_count = juce::jlimit (1, 8, juce::SystemStats::getNumCpus() - 2);
    codec->thread_type = FF_THREAD_SLICE;
    if (out->oformat->flags & AVFMT_GLOBALHEADER) codec->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    av_opt_set (codec->priv_data, "profile", "dnxhr_sq", 0);

    int e = avcodec_open2 (codec.get(), encoder, nullptr);
    if (e >= 0) e = avcodec_parameters_from_context (stream->codecpar, codec.get());
    if (e < 0) return juce::Result::fail (reason (e));

    stream->time_base = codec->time_base;
    stream->avg_frame_rate = rate;
    stream->sample_aspect_ratio = p->sample_aspect_ratio;

    for (int i = 0; i < p->nb_coded_side_data; ++i)
        if (p->coded_side_data[i].type == AV_PKT_DATA_DISPLAYMATRIX)
            if (auto* d = av_packet_side_data_new (&stream->codecpar->coded_side_data, &stream->codecpar->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX, p->coded_side_data[i].size, 0))
                std::memcpy (d->data, p->coded_side_data[i].data, p->coded_side_data[i].size);

    // A otros fps, el numero de cuadro del TC puede no existir: se pasa a su equivalente
    if (auto tc = startTimecode (*decoder.format); tc.isNotEmpty())
    {
        if (otherRate)
        {
            const int frame = (int) (tc.getTrailingIntValue() * av_q2d (rate) / av_q2d (decoder.rate));
            tc = tc.dropLastCharacters (2) + juce::String (frame).paddedLeft ('0', 2);
        }

        av_dict_set (&stream->metadata, "timecode", tc.toRawUTF8(), 0);
    }

    // En un archivo provisional: si se corta a medias, no queda un video que parece bueno
    const auto temp = destination.getSiblingFile (destination.getFileNameWithoutExtension() + ".parcial.mov");
    temp.deleteFile();
    auto fail = [&] (const juce::String& why) { out.reset(); temp.deleteFile(); return juce::Result::fail (why); };

    if ((e = avio_open (&out->pb, temp.getFullPathName().toRawUTF8(), AVIO_FLAG_WRITE)) < 0 || (e = avformat_write_header (out.get(), nullptr)) < 0)
        return fail (reason (e));

    Scaler scaler;
    Packet packet (av_packet_alloc());

    auto drain = [&]
    {
        while (avcodec_receive_packet (codec.get(), packet.get()) >= 0)
        {
            packet->stream_index = stream->index;
            packet->duration = 1;
            av_packet_rescale_ts (packet.get(), codec->time_base, stream->time_base);
            if (const int w = av_interleaved_write_frame (out.get(), packet.get()); w < 0) return w;
        }
        return 0;
    };

    for (std::int64_t i = 0; i < frames; ++i)
    {
        const auto* f = decoder.frame (otherRate ? juce::jmin (decoder.frames - 1, av_rescale_q_rnd (i, av_inv_q (rate), av_inv_q (decoder.rate), AV_ROUND_DOWN)) : i);
        if (f == nullptr) return fail (juce::String (u8"No se puede leer el cuadro ") + juce::String (i));

        Frame yuv (av_frame_alloc());
        if (! convert (scaler, *f, *yuv, width, height, AV_PIX_FMT_YUV422P)) return fail (u8"No se puede convertir la imagen");
        yuv->pts = i;
        yuv->sample_aspect_ratio = p->sample_aspect_ratio;

        if ((e = avcodec_send_frame (codec.get(), yuv.get())) < 0 || (e = drain()) < 0) return fail (reason (e));
        if (progress != nullptr && ! progress ((double) (i + 1) / (double) frames)) return fail ("cancelado");
    }

    avcodec_send_frame (codec.get(), nullptr);
    if ((e = drain()) < 0 || (e = av_write_trailer (out.get())) < 0) return fail (reason (e));
    out.reset();

    if (! temp.moveFileTo (destination)) { temp.deleteFile(); return juce::Result::fail (juce::String (u8"No se puede escribir ") + destination.getFileName()); }
    return juce::Result::ok();
}

juce::String libraryInfo()
{
    return "FFmpeg " + juce::String (av_version_info()) + " (" + juce::String (avformat_license()) + ")";
}
} // namespace txs::VideoFile

#else   // sin FFmpeg (compilaciones de prueba en otros sistemas): no se puede importar video

namespace txs::VideoFile
{
static juce::String missing()            { return juce::String (u8"Esta compilación no incluye FFmpeg"); }

juce::String wildcard()                 { return {}; }
bool isVideo (const juce::File&)        { return false; }
juce::String libraryInfo()              { return {}; }

std::unique_ptr<Video::Source> open (const juce::File&, juce::String& error, int, int)
{
    error = missing();
    return {};
}

juce::Result extractAudio (const juce::File&, const juce::File&, juce::Array<juce::File>&, const Progress&) { return juce::Result::fail (missing()); }
juce::Result convertToIntra (const juce::File&, const juce::File&, const Progress&, int, int)                        { return juce::Result::fail (missing()); }
} // namespace txs::VideoFile

#endif
