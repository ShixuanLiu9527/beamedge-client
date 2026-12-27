#include "ui/audio_playback.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <QAudio>
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QIODevice>
#include <QMediaDevices>
#include <QMetaObject>
#include <QThread>
#include "core/audio_calibration.h"
#include "core/waveform_buffer.h"
#include "ui/i18n.h"

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kAudioPeakHeadroom = 0.90;
    constexpr double kAudioBufferDurationUs = 200000.0;
    constexpr double kAudioFadeSeconds = 0.005;

    struct Biquad
    {
        double b0 = 1.0;
        double b1 = 0.0;
        double b2 = 0.0;
        double a1 = 0.0;
        double a2 = 0.0;
        double z1 = 0.0;
        double z2 = 0.0;

        double process(double x)
        {
            const double y = this->b0 * x + this->z1;
            this->z1 = this->b1 * x - this->a1 * y + this->z2;
            this->z2 = this->b2 * x - this->a2 * y;
            return y;
        }
    };

    Biquad MakeLowpass(double sampleRate, double cutoffHz, double q)
    {
        Biquad filter;
        const double w0 = 2.0 * kPi * cutoffHz / sampleRate;
        const double cos_w0 = std::cos(w0);
        const double alpha = std::sin(w0) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        filter.b0 = (1.0 - cos_w0) / 2.0 / a0;
        filter.b1 = (1.0 - cos_w0) / a0;
        filter.b2 = filter.b0;
        filter.a1 = -2.0 * cos_w0 / a0;
        filter.a2 = (1.0 - alpha) / a0;
        return filter;
    }

    Biquad MakeHighpass(double sampleRate, double cutoffHz, double q)
    {
        Biquad filter;
        const double w0 = 2.0 * kPi * cutoffHz / sampleRate;
        const double cos_w0 = std::cos(w0);
        const double alpha = std::sin(w0) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        filter.b0 = (1.0 + cos_w0) / 2.0 / a0;
        filter.b1 = -(1.0 + cos_w0) / a0;
        filter.b2 = filter.b0;
        filter.a1 = -2.0 * cos_w0 / a0;
        filter.a2 = (1.0 - alpha) / a0;
        return filter;
    }

    class PlaybackAudioSource : public QIODevice
    {
    public:
        PlaybackAudioSource(const beamedge::client::WaveformBuffer *buffer,
                            double sourceRateHz, qint64 startSample, qint64 endSample,
                            double opAmpGain, double sensitivityDb,
                            double meanVoltage, double outputScale,
                            double lowerFrequencyHz, double upperFrequencyHz,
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
            const double out_rate = this->out_rate_ > 0 ? static_cast<double>(this->out_rate_) : 48000.0;
            if (std::isfinite(lowerFrequencyHz) && lowerFrequencyHz > 0.0)
            {
                const double cutoff = std::clamp(lowerFrequencyHz * 0.9, 10.0, out_rate * 0.4);
                this->highpass_ = MakeHighpass(out_rate, cutoff, 0.7071067811865476);
                this->highpass_enabled_ = true;
            }
            if (std::isfinite(upperFrequencyHz) && upperFrequencyHz > 0.0)
            {
                const double cutoff = std::min(out_rate * 0.45,
                                               std::max(1000.0, upperFrequencyHz * 1.1));
                if (cutoff > 10.0 && cutoff < out_rate * 0.49)
                {
                    // 4th-order Butterworth low-pass: two cascaded biquads.
                    this->lowpass_1_ = MakeLowpass(out_rate, cutoff, 0.5411961001461970);
                    this->lowpass_2_ = MakeLowpass(out_rate, cutoff, 1.3065629648763766);
                    this->lowpass_enabled_ = true;
                }
            }
            if (this->source_rate_ > 0.0 && this->out_rate_ > 0)
            {
                const double seconds = std::max(0.0,
                    static_cast<double>(this->end_sample_ - this->start_sample_) / this->source_rate_);
                this->total_output_frames_ = std::max<qint64>(
                    1, static_cast<qint64>(std::llround(seconds * this->out_rate_)));
            }
            this->fade_frames_ = std::max<qint64>(
                1, static_cast<qint64>(std::llround(kAudioFadeSeconds * out_rate)));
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
                double pcm = pressure / beamedge::client::kAudioFullScalePressurePeakPa *
                             this->output_scale_;
                if (this->highpass_enabled_)
                    pcm = this->highpass_.process(pcm);
                if (this->lowpass_enabled_)
                {
                    pcm = this->lowpass_1_.process(pcm);
                    pcm = this->lowpass_2_.process(pcm);
                }
                const double fade_in = std::clamp(
                    static_cast<double>(this->frame_index_ + 1) /
                        static_cast<double>(this->fade_frames_),
                    0.0, 1.0);
                const double fade_out = std::clamp(
                    static_cast<double>(this->total_output_frames_ - this->frame_index_) /
                        static_cast<double>(this->fade_frames_),
                    0.0, 1.0);
                pcm = std::clamp(pcm * std::min(fade_in, fade_out), -1.0, 1.0);
                ++this->frame_index_;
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
        bool highpass_enabled_ = false;
        Biquad highpass_;
        bool lowpass_enabled_ = false;
        Biquad lowpass_1_;
        Biquad lowpass_2_;
        qint64 total_output_frames_ = 1;
        qint64 fade_frames_ = 1;
        qint64 frame_index_ = 0;
    };
}

class beamedge::client::PlaybackAudioPlayer::Worker : public QObject
{
public:
    ~Worker() override
    {
        this->stopNow();
    }

    bool startNow(const QAudioDevice &device,
                  const beamedge::client::WaveformBuffer *buffer,
                  double sourceRateHz, qint64 startSample, qint64 endSample,
                  double opAmpGain, double sensitivityDb,
                  double lowerFrequencyHz, double upperFrequencyHz,
                  double volume, QString *error, double *outRate)
    {
        this->stopNow();
        if (error != nullptr)
            error->clear();
        if (outRate != nullptr)
            *outRate = 0.0;
        if (device.isNull())
        {
            if (error != nullptr)
                *error = I18N("没有可用的音频输出设备");
            return false;
        }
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
                if (error != nullptr)
                    *error = I18N("音频输出设备格式不支持");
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
            const double pressure = beamedge::client::SoundPressurePaFromAdcVoltage(
                ac_voltage, opAmpGain, sensitivityDb);
            const double pcm = pressure / beamedge::client::kAudioFullScalePressurePeakPa;
            if (std::isfinite(pcm))
                peak_pcm = std::max(peak_pcm, std::abs(pcm));
        }
        const double output_scale = peak_pcm > kAudioPeakHeadroom ? kAudioPeakHeadroom / peak_pcm : 1.0;
        auto *source = new PlaybackAudioSource(buffer, sourceRateHz, startSample, endSample,
                                               opAmpGain, sensitivityDb, mean_voltage,
                                               output_scale, lowerFrequencyHz, upperFrequencyHz,
                                               format);
        auto *sink = new QAudioSink(device, format, this);
        const qint64 buffer_bytes = format.bytesForDuration(
            static_cast<qint64>(kAudioBufferDurationUs));
        if (buffer_bytes > 0)
            sink->setBufferSize(static_cast<int>(
                std::min<qint64>(buffer_bytes, std::numeric_limits<int>::max())));
        sink->setVolume(volume);
        connect(sink, &QAudioSink::stateChanged, this, [this, sink](QAudio::State state)
                {
                    if (this->sink_ != sink)
                        return;
                    if (state == QAudio::StoppedState && sink->error() != QAudio::NoError)
                        this->error_ = I18N("音频播放错误");
                });
        this->source_ = source;
        this->sink_ = sink;
        this->output_rate_hz_ = static_cast<double>(format.sampleRate());
        if (outRate != nullptr)
            *outRate = this->output_rate_hz_;
        sink->start(source);
        if (sink->error() != QAudio::NoError)
        {
            if (error != nullptr)
                *error = I18N("无法启动音频输出");
            this->stopNow();
            return false;
        }
        return true;
    }

    void stopNow()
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

    void setVolumeNow(double volume)
    {
        this->volume_ = std::clamp(volume, 0.0, 1.0);
        if (this->sink_ != nullptr)
            this->sink_->setVolume(this->volume_);
    }

    double volume() const { return this->volume_; }

private:
    QAudioSink *sink_ = nullptr;
    QIODevice *source_ = nullptr;
    double output_rate_hz_ = 0.0;
    double volume_ = 1.0;
    QString error_;
};

beamedge::client::PlaybackAudioPlayer::PlaybackAudioPlayer(QObject *parent)
    : QObject(parent)
{
    this->thread_ = new QThread(this);
    this->worker_ = new Worker;
    this->worker_->moveToThread(this->thread_);
    connect(this->thread_, &QThread::finished, this->worker_, &QObject::deleteLater);
    this->thread_->start();
}

beamedge::client::PlaybackAudioPlayer::~PlaybackAudioPlayer()
{
    this->stop();
    if (this->thread_ != nullptr)
    {
        this->thread_->quit();
        this->thread_->wait();
    }
}

bool beamedge::client::PlaybackAudioPlayer::isActive() const
{
    return this->active_.load();
}

bool beamedge::client::PlaybackAudioPlayer::start(const WaveformBuffer *buffer,
                                                  double sourceRateHz,
                                                  qint64 startSample,
                                                  qint64 endSample,
                                                  double opAmpGain,
                                                  double sensitivityDb,
                                                  double lowerFrequencyHz,
                                                  double upperFrequencyHz)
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
    if (this->worker_ == nullptr || this->thread_ == nullptr || !this->thread_->isRunning())
    {
        this->error_ = I18N("无法启动音频输出");
        return false;
    }
    Worker *worker = this->worker_;
    const double volume = this->volume_;
    bool ok = false;
    QString error;
    double rate = 0.0;
    QMetaObject::invokeMethod(worker, [worker, device, buffer, sourceRateHz,
                                       startSample, endSample, opAmpGain, sensitivityDb,
                                       lowerFrequencyHz, upperFrequencyHz, volume,
                                       &ok, &error, &rate]()
                              {
                                  ok = worker->startNow(device, buffer, sourceRateHz,
                                                        startSample, endSample,
                                                        opAmpGain, sensitivityDb,
                                                        lowerFrequencyHz, upperFrequencyHz,
                                                        volume, &error, &rate);
                              },
                              Qt::BlockingQueuedConnection);
    this->error_ = error;
    this->output_rate_hz_ = rate;
    this->active_.store(ok);
    return ok;
}

void beamedge::client::PlaybackAudioPlayer::setVolume(double volume)
{
    if (!std::isfinite(volume))
        volume = 0.0;
    this->volume_ = std::clamp(volume, 0.0, 1.0);
    if (this->worker_ == nullptr || this->thread_ == nullptr || !this->thread_->isRunning())
        return;
    Worker *worker = this->worker_;
    const double value = this->volume_;
    QMetaObject::invokeMethod(worker, [worker, value]() { worker->setVolumeNow(value); },
                              Qt::BlockingQueuedConnection);
}

void beamedge::client::PlaybackAudioPlayer::stop()
{
    if (this->worker_ != nullptr && this->thread_ != nullptr && this->thread_->isRunning())
    {
        Worker *worker = this->worker_;
        QMetaObject::invokeMethod(worker, [worker]() { worker->stopNow(); },
                                  Qt::BlockingQueuedConnection);
    }
    this->active_.store(false);
    this->output_rate_hz_ = 0.0;
}
