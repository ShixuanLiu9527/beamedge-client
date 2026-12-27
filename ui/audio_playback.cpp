#include "ui/audio_playback.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>
#include <QAudio>
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QIODevice>
#include <QMediaDevices>
#include "core/audio_calibration.h"
#include "core/waveform_buffer.h"
#include "ui/i18n.h"

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kAudioPeakHeadroom = 0.90;

    class PlaybackAudioSource : public QIODevice
    {
    public:
        PlaybackAudioSource(const beamedge::client::WaveformBuffer *buffer,
                            double sourceRateHz, qint64 startSample, qint64 endSample,
                            double opAmpGain, double sensitivityDb,
                            double meanVoltage, double outputScale,
                            const QAudioFormat &format, QObject *parent = nullptr)
            : QIODevice(parent), buffer_(buffer), source_rate_(sourceRateHz),
              out_rate_(format.sampleRate()), channels_(std::max(1, format.channelCount())),
              sample_format_(format.sampleFormat()), bytes_per_sample_(
                  std::max(1, format.bytesPerSample())),
              start_sample_(startSample), end_sample_(endSample),
              source_position_(static_cast<double>(startSample)),
              op_amp_gain_(opAmpGain), sensitivity_db_(sensitivityDb),
              mean_voltage_(meanVoltage), output_scale_(outputScale)
        {
            this->open(QIODevice::ReadOnly);
        }

        bool isSequential() const override { return true; }

        bool atEnd() const override
        {
            return this->source_position_ >= static_cast<double>(this->end_sample_) ||
                   this->buffer_ == nullptr || this->end_sample_ <= this->start_sample_;
        }

        qint64 bytesAvailable() const override
        {
            if (this->atEnd() || this->source_rate_ <= 0.0 || this->out_rate_ <= 0)
                return 0;
            const double remaining_source =
                static_cast<double>(this->end_sample_) - this->source_position_;
            const double remaining_out =
                remaining_source * static_cast<double>(this->out_rate_) / this->source_rate_;
            const qint64 frames = static_cast<qint64>(std::ceil(std::max(0.0, remaining_out)));
            return frames * this->bytesPerFrame();
        }

    protected:
        qint64 readData(char *data, qint64 maxSize) override
        {
            if (data == nullptr || maxSize <= 0 || this->atEnd() ||
                this->source_rate_ <= 0.0 || this->out_rate_ <= 0 || this->channels_ < 1 ||
                this->bytes_per_sample_ <= 0 || this->buffer_ == nullptr)
                return 0;
            const qint64 bytes_per_frame = this->bytesPerFrame();
            const qint64 frames_wanted = maxSize / bytes_per_frame;
            if (frames_wanted <= 0)
                return 0;

            const double step = this->source_rate_ / static_cast<double>(this->out_rate_);
            qint64 frames_written = 0;
            for (qint64 frame = 0; frame < frames_wanted; ++frame)
            {
                if (this->source_position_ >= static_cast<double>(this->end_sample_))
                    break;
                const double sample_voltage =
                    this->sampleAtPosition(this->source_position_, step) - this->mean_voltage_;
                const double pressure = beamedge::client::SoundPressurePaFromAdcVoltage(
                    sample_voltage, this->op_amp_gain_, this->sensitivity_db_);
                const double pcm = std::clamp(
                    pressure / beamedge::client::kAudioFullScalePressurePeakPa * this->output_scale_,
                    -1.0, 1.0);
                char *frame_out = data + frame * bytes_per_frame;
                for (int channel = 0; channel < this->channels_; ++channel)
                    this->writeSample(frame_out + channel * this->bytes_per_sample_, pcm);
                ++frames_written;
                this->source_position_ += step;
            }
            return frames_written * bytes_per_frame;
        }

        qint64 writeData(const char *, qint64) override { return -1; }

    private:
        qint64 bytesPerFrame() const
        {
            return static_cast<qint64>(this->channels_) * this->bytes_per_sample_;
        }

        double sampleAtPosition(double position, double step) const
        {
            // Lanczos-4 band-limited resampling; when downsampling, scale the
            // kernel support to suppress aliasing above the output Nyquist.
            const double scale = std::max(1.0, step);
            constexpr double kLanczosA = 4.0;
            const double support = kLanczosA * scale;
            const qint64 first = static_cast<qint64>(std::ceil(position - support));
            const qint64 last = static_cast<qint64>(std::floor(position + support));
            const auto sinc = [](double x)
            {
                if (std::abs(x) < 1e-12)
                    return 1.0;
                const double px = kPi * x;
                return std::sin(px) / px;
            };
            double weighted_sum = 0.0;
            double weight_sum = 0.0;
            for (qint64 index = first; index <= last; ++index)
            {
                const double x = (static_cast<double>(index) - position) / scale;
                if (std::abs(x) >= kLanczosA)
                    continue;
                float value = 0.0f;
                if (!this->buffer_->sampleAt(index, &value))
                    continue;
                const double weight = sinc(x) * sinc(x / kLanczosA);
                weighted_sum += static_cast<double>(value) * weight;
                weight_sum += weight;
            }
            return std::abs(weight_sum) > 1e-12 ? weighted_sum / weight_sum : 0.0;
        }

        void writeSample(char *out, double pcm) const
        {
            switch (this->sample_format_)
            {
            case QAudioFormat::UInt8:
            {
                const quint8 value = static_cast<quint8>(
                    std::clamp(std::lround(pcm * 127.0) + 128L, 0L, 255L));
                *out = static_cast<char>(value);
                break;
            }
            case QAudioFormat::Int16:
            {
                const qint16 value = static_cast<qint16>(
                    std::clamp(std::lround(pcm * 32767.0), -32768L, 32767L));
                std::memcpy(out, &value, sizeof(value));
                break;
            }
            case QAudioFormat::Int32:
            {
                const qint32 value = static_cast<qint32>(
                    std::clamp(std::llround(pcm * 2147483647.0),
                               static_cast<long long>(-2147483648LL),
                               static_cast<long long>(2147483647LL)));
                std::memcpy(out, &value, sizeof(value));
                break;
            }
            case QAudioFormat::Float:
            default:
            {
                const float value = static_cast<float>(pcm);
                std::memcpy(out, &value, sizeof(value));
                break;
            }
            }
        }

        const beamedge::client::WaveformBuffer *buffer_ = nullptr;
        double source_rate_ = 0.0;
        int out_rate_ = 0;
        int channels_ = 1;
        QAudioFormat::SampleFormat sample_format_ = QAudioFormat::Int16;
        int bytes_per_sample_ = 2;
        qint64 start_sample_ = 0;
        qint64 end_sample_ = 0;
        double source_position_ = 0.0;
        double op_amp_gain_ = 1.0;
        double sensitivity_db_ = 0.0;
        double mean_voltage_ = 0.0;
        double output_scale_ = 1.0;
    };
}

beamedge::client::PlaybackAudioPlayer::PlaybackAudioPlayer(QObject *parent)
    : QObject(parent)
{
}

beamedge::client::PlaybackAudioPlayer::~PlaybackAudioPlayer()
{
    this->stop();
}

bool beamedge::client::PlaybackAudioPlayer::isActive() const
{
    return this->sink_ != nullptr && this->source_ != nullptr;
}

bool beamedge::client::PlaybackAudioPlayer::start(const WaveformBuffer *buffer,
                                                  double sourceRateHz,
                                                  qint64 startSample,
                                                  qint64 endSample,
                                                  double opAmpGain,
                                                  double sensitivityDb)
{
    this->stop();
    this->error_.clear();
    this->output_rate_hz_ = 0.0;
    if (buffer == nullptr || buffer->count() <= 0 || !(sourceRateHz > 0.0) ||
        !std::isfinite(sourceRateHz) || !std::isfinite(opAmpGain) ||
        !std::isfinite(sensitivityDb) || opAmpGain <= 0.0)
    {
        this->error_ = I18N("回放音频参数无效");
        return false;
    }
    startSample = std::max<qint64>(buffer->firstSampleIndex(),
                                   std::min<qint64>(startSample, buffer->lastSampleIndex()));
    endSample = std::max<qint64>(startSample,
                                 std::min<qint64>(endSample, buffer->lastSampleIndex()));
    if (endSample <= startSample)
    {
        this->error_ = I18N("回放范围为空");
        return false;
    }

    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (device.isNull())
    {
        this->error_ = I18N("没有可用的音频输出设备");
        return false;
    }
    // Use the device's preferred format/rate; unusual source rates such as
    // 79872.204 Hz are resampled with a band-limited kernel instead of being
    // passed to the OS audio engine directly.
    QAudioFormat format = device.preferredFormat();
    if (format.sampleRate() <= 0 || format.channelCount() <= 0 ||
        format.sampleFormat() == QAudioFormat::Unknown ||
        format.bytesPerSample() <= 0)
    {
        format = QAudioFormat();
        format.setSampleRate(48000);
        format.setChannelCount(2);
        format.setSampleFormat(QAudioFormat::Int16);
    }
    if (!device.isFormatSupported(format))
    {
        QAudioFormat fallback;
        fallback.setSampleRate(48000);
        fallback.setChannelCount(format.channelCount() > 0 ? format.channelCount() : 2);
        fallback.setSampleFormat(QAudioFormat::Int16);
        if (!device.isFormatSupported(fallback))
        {
            this->error_ = I18N("音频输出设备格式不支持");
            return false;
        }
        format = fallback;
    }

    double mean_voltage = 0.0;
    qint64 sample_count = 0;
    for (qint64 index = startSample; index < endSample; ++index)
    {
        float voltage = 0.0f;
        if (!buffer->sampleAt(index, &voltage))
            continue;
        mean_voltage += static_cast<double>(voltage);
        ++sample_count;
    }
    if (sample_count > 0)
        mean_voltage /= static_cast<double>(sample_count);

    double peak_pcm = 0.0;
    for (qint64 index = startSample; index < endSample; ++index)
    {
        float voltage = 0.0f;
        if (!buffer->sampleAt(index, &voltage))
            continue;
        const double ac_voltage = static_cast<double>(voltage) - mean_voltage;
        const double pressure = SoundPressurePaFromAdcVoltage(ac_voltage, opAmpGain, sensitivityDb);
        const double pcm = pressure / kAudioFullScalePressurePeakPa;
        if (std::isfinite(pcm))
            peak_pcm = std::max(peak_pcm, std::abs(pcm));
    }
    const double output_scale = peak_pcm > kAudioPeakHeadroom ? kAudioPeakHeadroom / peak_pcm : 1.0;
    auto *source = new PlaybackAudioSource(buffer, sourceRateHz, startSample, endSample,
                                           opAmpGain, sensitivityDb, mean_voltage,
                                           output_scale, format);
    auto *sink = new QAudioSink(device, format, this);
    const qint64 buffer_bytes = format.bytesForDuration(60000);
    if (buffer_bytes > 0)
        sink->setBufferSize(static_cast<int>(
            std::min<qint64>(buffer_bytes, std::numeric_limits<int>::max())));
    sink->setVolume(this->volume_);
    connect(sink, &QAudioSink::stateChanged, this, [this, sink](QAudio::State state)
            {
                if (this->sink_ != sink)
                    return;
                if (state == QAudio::StoppedState && sink->error() != QAudio::NoError)
                {
                    this->error_ = I18N("音频播放错误");
                }
            });
    this->source_ = source;
    this->sink_ = sink;
    this->output_rate_hz_ = static_cast<double>(format.sampleRate());
    sink->start(source);
    if (sink->error() != QAudio::NoError)
    {
        this->error_ = I18N("无法启动音频输出");
        this->stop();
        return false;
    }
    return true;
}

void beamedge::client::PlaybackAudioPlayer::setVolume(double volume)
{
    if (!std::isfinite(volume))
        volume = 0.0;
    this->volume_ = std::clamp(volume, 0.0, 1.0);
    if (this->sink_ != nullptr)
        this->sink_->setVolume(this->volume_);
}

void beamedge::client::PlaybackAudioPlayer::stop()
{
    if (this->sink_ != nullptr)
    {
        QAudioSink *sink = this->sink_;
        this->sink_ = nullptr;
        disconnect(sink, nullptr, this, nullptr);
        sink->stop();
        delete sink;
    }
    if (this->source_ != nullptr)
    {
        QIODevice *source = this->source_;
        this->source_ = nullptr;
        source->close();
        delete source;
    }
    this->output_rate_hz_ = 0.0;
}
