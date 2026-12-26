#include "ui/widgets/spectrum_widget.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>
#include <fftw3.h>
#include <QFontMetrics>
#include <QImage>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRegion>
#include <QTimer>
#include "ui/i18n.h"

namespace
{
    const QColor kBackground(26, 26, 26);
    const QColor kPlotBackground(20, 20, 20);
    const QColor kGrid(62, 62, 62);
    const QColor kAxis(190, 190, 190);
    const QColor kText(235, 235, 235);
    const QColor kCurve(80, 180, 255);
    const QColor kStftA(255, 159, 67);
    const QColor kStftB(200, 200, 200);
    constexpr double kPi = 3.14159265358979323846;
    constexpr int kMaxStftFrames = 2000;

    QString FormatFrequency(double hz, double step = 0.0)
    {
        const double abs_step = std::abs(step);
        if (!std::isfinite(abs_step) || abs_step <= 0.0)
        {
            if (hz >= 1000.0)
                return QStringLiteral("%1k").arg(hz / 1000.0, 0, 'f',
                                                 hz >= 10000.0 ? 0 : 1);
            return QStringLiteral("%1").arg(hz, 0, 'f', hz >= 100.0 ? 0 : 1);
        }
        if (hz >= 1000.0)
        {
            const double scaled_step = abs_step / 1000.0;
            const int needed = static_cast<int>(
                std::ceil(-std::log10(scaled_step) - 1e-9));
            const int decimals = std::clamp(std::max(1, needed), 1, 6);
            return QStringLiteral("%1k").arg(hz / 1000.0, 0, 'f', decimals);
        }
        const int needed = static_cast<int>(
            std::ceil(-std::log10(abs_step) - 1e-9));
        int decimals = std::max(hz >= 100.0 ? 0 : 1, needed);
        decimals = std::clamp(decimals, 0, 6);
        return QStringLiteral("%1").arg(hz, 0, 'f', decimals);
    }

    QString FormatTimeAxis(double seconds, double step)
    {
        int decimals = 2;
        if (std::isfinite(step) && step > 0.0)
            decimals = std::max(
                decimals,
                static_cast<int>(std::ceil(-std::log10(step) - 1e-9)));
        decimals = std::clamp(decimals, 0, 6);
        return QString::number(seconds, 'f', decimals);
    }

    double WindowValue(beamedge::client::SpectrumWindow window, int index, int count)
    {
        if (count <= 1)
            return 1.0;
        const double phase = 2.0 * kPi * static_cast<double>(index) /
                             static_cast<double>(count - 1);
        switch (window)
        {
        case beamedge::client::SpectrumWindow::Rectangular:
            return 1.0;
        case beamedge::client::SpectrumWindow::Hamming:
            return 0.54 - 0.46 * std::cos(phase);
        case beamedge::client::SpectrumWindow::Blackman:
            return 0.42 - 0.5 * std::cos(phase) + 0.08 * std::cos(2.0 * phase);
        case beamedge::client::SpectrumWindow::Hann:
        default:
            return 0.5 * (1.0 - std::cos(phase));
        }
    }

    QColor StftColor(double value)
    {
        struct Stop
        {
            double t;
            int r;
            int g;
            int b;
        };
        static const Stop stops[] = {
            {0.00, 68, 1, 84},
            {0.25, 59, 82, 139},
            {0.50, 33, 145, 140},
            {0.75, 94, 201, 98},
            {1.00, 253, 231, 37},
        };
        value = std::max(0.0, std::min(1.0, value));
        for (size_t i = 1; i < sizeof(stops) / sizeof(stops[0]); ++i)
        {
            if (value <= stops[i].t)
            {
                const Stop &a = stops[i - 1];
                const Stop &b = stops[i];
                const double ratio = (value - a.t) / std::max(1e-9, b.t - a.t);
                return QColor(static_cast<int>(a.r + (b.r - a.r) * ratio),
                              static_cast<int>(a.g + (b.g - a.g) * ratio),
                              static_cast<int>(a.b + (b.b - a.b) * ratio));
            }
        }
        return QColor(stops[4].r, stops[4].g, stops[4].b);
    }

    std::vector<double> ResampleSamples(const QVector<float> &samples,
                                        double sourceRate, double targetRate,
                                        double *effectiveRate)
    {
        if (targetRate <= 0.0 || std::abs(targetRate - sourceRate) <= 1e-9 * sourceRate)
        {
            *effectiveRate = sourceRate;
            std::vector<double> copy(static_cast<size_t>(samples.size()));
            for (int i = 0; i < samples.size(); ++i)
                copy[static_cast<size_t>(i)] = static_cast<double>(samples[i]);
            return copy;
        }

        *effectiveRate = targetRate;
        const int last = std::max(0, static_cast<int>(samples.size()) - 1);
        const int requested = std::max(2, static_cast<int>(std::llround(
            static_cast<double>(last) * targetRate / sourceRate)) + 1);
        const int count = std::min(beamedge::client::SpectrumWidget::kMaxInputSamples, requested);
        std::vector<double> result(static_cast<size_t>(count));
        for (int i = 0; i < count; ++i)
        {
            const double position = static_cast<double>(i) * sourceRate / targetRate;
            const int index = std::max(0, std::min(last,
                                                   static_cast<int>(std::floor(position))));
            const int next = std::min(last, index + 1);
            const double fraction = position - std::floor(position);
            result[static_cast<size_t>(i)] =
                static_cast<double>(samples[index]) * (1.0 - fraction) +
                static_cast<double>(samples[next]) * fraction;
        }
        return result;
    }
}

beamedge::client::SpectrumWidget::SpectrumWidget(QWidget *parent)
    : QWidget(parent)
{
    this->setMinimumWidth(320);
    this->setMinimumHeight(150);
    this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    this->setMouseTracking(true);
    this->worker_ = std::thread([this]() { this->workerLoop(); });

    this->refreshTimer_ = new QTimer(this);
    this->refreshTimer_->setInterval(100);
    connect(this->refreshTimer_, &QTimer::timeout, this, [this]()
            {
                quint64 generation = 0;
                {
                    std::lock_guard<std::mutex> lock(this->mutex_);
                    generation = this->resultGeneration_;
                }
                if (generation != 0 && generation != this->refreshedGeneration_)
                {
                    this->refreshedGeneration_ = generation;
                    this->update();
                }
            });
    this->refreshTimer_->start();
}

beamedge::client::SpectrumWidget::~SpectrumWidget()
{
    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        this->stop_ = true;
    }
    this->condition_.notify_all();
    if (this->worker_.joinable())
        this->worker_.join();
    this->destroyPlan();
}

void beamedge::client::SpectrumWidget::setInput(const QVector<float> &samples, double sampleRateHz)
{
    if (samples.isEmpty() || !std::isfinite(sampleRateHz) || sampleRateHz <= 0.0)
        return;
    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        if (this->stop_)
            return;
        this->pendingSamples_ = samples;
        this->pendingRate_ = sampleRateHz;
        this->statusMessage_.clear();
        this->pending_ = true;
        ++this->pendingGeneration_;
    }
    this->condition_.notify_one();
}

void beamedge::client::SpectrumWidget::setStatusMessage(const QString &message)
{
    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        this->pending_ = false;
        this->pendingSamples_.clear();
        this->result_ = std::make_shared<Result>();
        this->hasData_ = false;
        this->statusMessage_ = message;
        this->cursorVisible_ = false;
        this->cursorDragging_ = false;
        this->stftMeasureDrag_ = 0;
        this->stftMeasureHover_ = 0;
        ++this->pendingGeneration_;
        ++this->resultGeneration_;
    }
    this->update();
}

void beamedge::client::SpectrumWidget::clear()
{
    const bool had_zoom = this->frequencyZoomActive_ ||
                          !this->frequencyZoomHistory_.empty();
    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        this->pending_ = false;
        this->pendingSamples_.clear();
        this->result_ = std::make_shared<Result>();
        this->hasData_ = false;
        this->statusMessage_.clear();
        this->cursorVisible_ = false;
        this->cursorDragging_ = false;
        this->selecting_ = false;
        this->frequencyZoomActive_ = false;
        this->frequencyZoomMinHz_ = 0.0;
        this->frequencyZoomMaxHz_ = 0.0;
        this->frequencyZoomHistory_.clear();
        this->stftMeasureDrag_ = 0;
        this->stftMeasureHover_ = 0;
        ++this->pendingGeneration_;
        ++this->resultGeneration_;
    }
    this->update();
    if (had_zoom)
        emit this->frequencyZoomChanged();
}

void beamedge::client::SpectrumWidget::setWindow(SpectrumWindow window)
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->settings_.window = window;
}

void beamedge::client::SpectrumWidget::setRemoveDc(bool enabled)
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->settings_.removeDc = enabled;
}

void beamedge::client::SpectrumWidget::setResampleRate(double targetRateHz)
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->settings_.resampleRateHz = std::isfinite(targetRateHz) && targetRateHz > 0.0
                                         ? targetRateHz
                                         : 0.0;
}

void beamedge::client::SpectrumWidget::setDisplayMode(SpectrumDisplayMode mode)
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->settings_.displayMode = mode;
}

void beamedge::client::SpectrumWidget::setStftIntervalSeconds(double seconds)
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->settings_.stftIntervalSeconds = std::isfinite(seconds) && seconds > 0.0
                                              ? seconds
                                              : 0.02;
}

void beamedge::client::SpectrumWidget::setTimeOffsetSeconds(double seconds)
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->settings_.timeOffsetSeconds =
        std::isfinite(seconds) && seconds > 0.0 ? seconds : 0.0;
}

void beamedge::client::SpectrumWidget::setSpectrumPowerMode(bool powerDb)
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->settings_.spectrumPowerDb = powerDb;
}

void beamedge::client::SpectrumWidget::setStftPowerMode(bool powerDb)
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->settings_.stftPowerDb = powerDb;
}

void beamedge::client::SpectrumWidget::setStftOverlap(double overlapFraction)
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->settings_.stftOverlap =
        std::isfinite(overlapFraction)
            ? std::clamp(overlapFraction, 0.0, 0.95)
            : 0.5;
}

void beamedge::client::SpectrumWidget::setStftInfoText(const QString &text)
{
    this->stftInfoText_ = text;
    this->update();
}

void beamedge::client::SpectrumWidget::setSpectrumMeasureCursorsVisible(bool visible)
{
    this->spectrumMeasureCursorsVisible_ = visible;
    if (!visible)
    {
        this->spectrumMeasureDrag_ = 0;
        this->spectrumMeasureHover_ = 0;
        this->unsetCursor();
    }
    this->update();
}

void beamedge::client::SpectrumWidget::setStftMeasureCursorsVisible(bool visible)
{
    this->stftMeasureCursorsVisible_ = visible;
    if (!visible)
    {
        this->stftMeasureDrag_ = 0;
        this->stftMeasureHover_ = 0;
        this->unsetCursor();
    }
    this->update();
}

void beamedge::client::SpectrumWidget::setFrequencyRange(double minHz, double maxHz)
{
    const bool had_zoom = this->frequencyZoomActive_ ||
                          !this->frequencyZoomHistory_.empty();
    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        if (!std::isfinite(minHz) || minHz < 0.0)
            minHz = 0.0;
        if (!std::isfinite(maxHz) || maxHz < 0.0)
            maxHz = 0.0;
        if (maxHz > 0.0 && maxHz <= minHz)
            maxHz = minHz + 1.0;
        this->settings_.frequencyMinHz = minHz;
        this->settings_.frequencyLimitHz = maxHz;
        this->frequencyZoomActive_ = false;
        this->frequencyZoomMinHz_ = 0.0;
        this->frequencyZoomMaxHz_ = 0.0;
        this->frequencyZoomHistory_.clear();
        this->selecting_ = false;
    }
    if (had_zoom)
        emit this->frequencyZoomChanged();
}

void beamedge::client::SpectrumWidget::setRangeSelectionEnabled(bool enabled)
{
    if (this->rangeSelectionEnabled_ == enabled)
        return;
    this->rangeSelectionEnabled_ = enabled;
    if (!enabled)
    {
        this->selecting_ = false;
        this->unsetCursor();
    }
    this->update();
}

void beamedge::client::SpectrumWidget::resetFrequencyZoom()
{
    if (!this->frequencyZoomActive_ && !this->selecting_ &&
        this->frequencyZoomHistory_.empty())
        return;
    this->frequencyZoomActive_ = false;
    this->frequencyZoomMinHz_ = 0.0;
    this->frequencyZoomMaxHz_ = 0.0;
    this->frequencyZoomHistory_.clear();
    this->selecting_ = false;
    this->unsetCursor();
    this->update();
    emit this->frequencyZoomChanged();
}

void beamedge::client::SpectrumWidget::zoomOutFrequency()
{
    if (!this->frequencyZoomActive_ && this->frequencyZoomHistory_.empty())
        return;
    if (!this->frequencyZoomHistory_.empty())
    {
        const std::pair<double, double> previous = this->frequencyZoomHistory_.back();
        this->frequencyZoomHistory_.pop_back();
        this->frequencyZoomActive_ = true;
        this->frequencyZoomMinHz_ = previous.first;
        this->frequencyZoomMaxHz_ = previous.second;
    }
    else
    {
        this->frequencyZoomActive_ = false;
        this->frequencyZoomMinHz_ = 0.0;
        this->frequencyZoomMaxHz_ = 0.0;
    }
    this->selecting_ = false;
    this->unsetCursor();
    this->update();
    emit this->frequencyZoomChanged();
}

bool beamedge::client::SpectrumWidget::hasData() const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    return this->hasData_;
}

bool beamedge::client::SpectrumWidget::spectrumExportData(ExportData *data) const
{
    if (data == nullptr)
        return false;
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (!this->hasData_ || this->result_->stft || this->result_->magnitudes.isEmpty())
        return false;
    data->frequencies = this->result_->frequencies;
    data->magnitudes = this->result_->magnitudes;
    data->sampleRateHz = this->result_->sampleRateHz;
    data->sourceSamples = this->result_->sourceSamples;
    data->fftSize = this->result_->fftSize;
    return true;
}

bool beamedge::client::SpectrumWidget::stftExportData(StftExportData *data) const
{
    if (data == nullptr)
        return false;
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (!this->hasData_ || !this->result_->stft ||
        this->result_->stftFrames <= 0 || this->result_->stftBins <= 0 ||
        this->result_->stftMagnitudes.isEmpty())
        return false;
    data->times = this->result_->stftTimes;
    for (double &time : data->times)
        time += this->result_->stftStartSeconds;
    data->frequencies = this->result_->stftFrequencies;
    data->magnitudes = this->result_->stftMagnitudes;
    data->sampleRateHz = this->result_->sampleRateHz;
    data->overlap = this->settings_.stftOverlap;
    data->fftSize = this->result_->fftSize;
    data->frames = this->result_->stftFrames;
    data->bins = this->result_->stftBins;
    return true;
}

QImage beamedge::client::SpectrumWidget::renderImage(const QSize &logicalSize, qreal scale)
{
    scale = std::max(1.0, scale);
    const QSize logical = logicalSize.isValid() && logicalSize.width() > 0 &&
                                  logicalSize.height() > 0
                              ? logicalSize
                              : this->size();
    QImage image(logical * scale, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(1.0);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(scale, scale);
    this->paintScene(painter, logical, false);
    return image;
}

bool beamedge::client::SpectrumWidget::computeCancelled(quint64 generation) const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    return this->stop_ || this->pendingGeneration_ != generation;
}

void beamedge::client::SpectrumWidget::workerLoop()
{
    while (true)
    {
        QVector<float> samples;
        double sample_rate = 0.0;
        Settings settings;
        quint64 generation = 0;
        {
            std::unique_lock<std::mutex> lock(this->mutex_);
            this->condition_.wait(lock, [this]() { return this->stop_ || this->pending_; });
            if (this->stop_)
                return;
            samples = this->pendingSamples_;
            sample_rate = this->pendingRate_;
            settings = this->settings_;
            generation = this->pendingGeneration_;
            this->pending_ = false;
        }
        if (samples.isEmpty() || sample_rate <= 0.0)
            continue;
        Result result = compute(samples, sample_rate, settings, generation);
        {
            std::lock_guard<std::mutex> lock(this->mutex_);
            if (!this->stop_ && this->pendingGeneration_ == generation)
            {
                this->result_ = std::make_shared<Result>(std::move(result));
                this->hasData_ = this->result_->stft
                                     ? (this->result_->stftFrames > 0 && this->result_->stftBins > 0)
                                     : !this->result_->magnitudes.isEmpty();
                ++this->resultGeneration_;
            }
        }
    }
}

void beamedge::client::SpectrumWidget::destroyPlan()
{
    if (this->plan_ != nullptr)
    {
        fftw_destroy_plan(static_cast<fftw_plan>(this->plan_));
        this->plan_ = nullptr;
    }
    if (this->planInput_ != nullptr)
    {
        fftw_free(this->planInput_);
        this->planInput_ = nullptr;
    }
    if (this->planOutput_ != nullptr)
    {
        fftw_free(this->planOutput_);
        this->planOutput_ = nullptr;
    }
    this->planSize_ = 0;
}

beamedge::client::SpectrumWidget::Result beamedge::client::SpectrumWidget::compute(
    const QVector<float> &samples, double sampleRateHz, const Settings &settings,
    quint64 generation)
{
    Result result;
    result.sampleRateHz = sampleRateHz;
    result.sourceSamples = static_cast<int>(samples.size());
    if (samples.isEmpty() || sampleRateHz <= 0.0 || this->computeCancelled(generation))
        return result;

    double effectiveRate = sampleRateHz;
    std::vector<double> data = ResampleSamples(samples, sampleRateHz,
                                               settings.resampleRateHz, &effectiveRate);
    if (data.size() < 2 || this->computeCancelled(generation))
        return result;

    result.sampleRateHz = effectiveRate;
    result.sourceSamples = static_cast<int>(data.size());
    if (settings.displayMode == SpectrumDisplayMode::Stft)
        return this->computeStft(data, effectiveRate, settings, generation);
    if (static_cast<int>(data.size()) > kMaxInputSamples)
    {
        data.erase(data.begin(),
                   data.begin() + (static_cast<int>(data.size()) - kMaxInputSamples));
    }
    result.sourceSamples = static_cast<int>(data.size());
    return this->computeSpectrum(data, effectiveRate, settings);
}

beamedge::client::SpectrumWidget::Result beamedge::client::SpectrumWidget::computeSpectrum(
    const std::vector<double> &samples, double sampleRateHz, const Settings &settings)
{
    Result result;
    result.sampleRateHz = sampleRateHz;
    result.sourceSamples = static_cast<int>(samples.size());
    const int fft_size = static_cast<int>(samples.size());
    if (fft_size < 2)
        return result;
    result.fftSize = fft_size;

    if (this->planSize_ != fft_size || this->plan_ == nullptr)
    {
        this->destroyPlan();
        this->planInput_ = static_cast<double *>(
            fftw_malloc(sizeof(double) * static_cast<size_t>(fft_size)));
        this->planOutput_ = fftw_malloc(
            sizeof(fftw_complex) * static_cast<size_t>(fft_size / 2 + 1));
        if (this->planInput_ == nullptr || this->planOutput_ == nullptr)
        {
            this->destroyPlan();
            return result;
        }
        this->plan_ = fftw_plan_dft_r2c_1d(
            fft_size, this->planInput_,
            static_cast<fftw_complex *>(this->planOutput_), FFTW_ESTIMATE);
        if (this->plan_ == nullptr)
        {
            this->destroyPlan();
            return result;
        }
        this->planSize_ = fft_size;
    }

    if (settings.removeDc)
    {
        double mean = 0.0;
        for (double value : samples)
            mean += value;
        mean /= std::max<size_t>(1, samples.size());
        for (int i = 0; i < fft_size; ++i)
            this->planInput_[i] = samples[static_cast<size_t>(i)] - mean;
    }
    else
    {
        for (int i = 0; i < fft_size; ++i)
            this->planInput_[i] = samples[static_cast<size_t>(i)];
    }

    double window_sum = 0.0;
    for (int i = 0; i < fft_size; ++i)
    {
        const double window = WindowValue(settings.window, i, fft_size);
        this->planInput_[i] *= window;
        window_sum += window;
    }
    if (window_sum <= 0.0)
        window_sum = 1.0;
    fftw_execute(static_cast<fftw_plan>(this->plan_));

    const fftw_complex *spectrum = static_cast<const fftw_complex *>(this->planOutput_);
    const int all_bins = fft_size / 2 + 1;
    const double nyquist = sampleRateHz / 2.0;
    const double min_hz = std::clamp(settings.frequencyMinHz, 0.0, nyquist);
    double max_hz = settings.frequencyLimitHz > 0.0
                        ? std::min(settings.frequencyLimitHz, nyquist)
                        : nyquist;
    if (max_hz <= min_hz)
        max_hz = std::min(nyquist, min_hz + 1.0);
    int first_bin = static_cast<int>(std::floor(min_hz * fft_size / sampleRateHz));
    first_bin = std::max(0, std::min(all_bins - 1, first_bin));
    int last_bin = static_cast<int>(std::floor(max_hz * fft_size / sampleRateHz));
    last_bin = std::max(first_bin, std::min(all_bins - 1, last_bin));

    result.frequencies.reserve(last_bin - first_bin + 1);
    result.magnitudes.reserve(last_bin - first_bin + 1);
    for (int k = first_bin; k <= last_bin; ++k)
    {
        const double magnitude =
            std::sqrt(spectrum[k][0] * spectrum[k][0] + spectrum[k][1] * spectrum[k][1]) /
            (window_sum * 0.5);
        const double gain = (k == 0 || k == fft_size / 2) ? 1.0 : 2.0;
        result.frequencies.push_back(static_cast<double>(k) * sampleRateHz / fft_size);
        result.magnitudes.push_back(magnitude * gain);
    }
    result.displayMinHz = min_hz;
    result.displayMaxHz = max_hz;
    return result;
}

beamedge::client::SpectrumWidget::Result beamedge::client::SpectrumWidget::computeStft(
    const std::vector<double> &samples, double sampleRateHz, const Settings &settings,
    quint64 generation)
{
    Result result;
    result.stft = true;
    result.sampleRateHz = sampleRateHz;
    result.sourceSamples = static_cast<int>(samples.size());
    if (samples.size() < 16)
        return result;

    int frame_size = std::max(16, static_cast<int>(std::llround(
        std::max(0.001, settings.stftIntervalSeconds) * sampleRateHz)));
    frame_size = std::min(frame_size, SpectrumWidget::kMaxStftFrameSize);
    frame_size = std::min(frame_size, static_cast<int>(samples.size()));
    if (frame_size < 16)
        return result;
    const double overlap = std::clamp(settings.stftOverlap, 0.0, 0.95);
    int hop = std::max(1, static_cast<int>(std::llround(
        static_cast<double>(frame_size) * (1.0 - overlap))));
    hop = std::min(hop, frame_size);
    result.fftSize = frame_size;
    result.stftStartSeconds = settings.timeOffsetSeconds;
    result.stftDurationSeconds = static_cast<double>(samples.size()) / sampleRateHz;

    const double nyquist = sampleRateHz / 2.0;
    const double min_hz = std::clamp(settings.frequencyMinHz, 0.0, nyquist);
    double max_hz = settings.frequencyLimitHz > 0.0
                        ? std::min(settings.frequencyLimitHz, nyquist)
                        : nyquist;
    if (max_hz <= min_hz)
        max_hz = std::min(nyquist, min_hz + 1.0);
    const int all_bins = frame_size / 2 + 1;
    int first_bin = static_cast<int>(std::floor(min_hz * frame_size / sampleRateHz));
    first_bin = std::max(0, std::min(all_bins - 1, first_bin));
    int last_bin = static_cast<int>(std::floor(max_hz * frame_size / sampleRateHz));
    last_bin = std::max(first_bin, std::min(all_bins - 1, last_bin));
    const int bins = last_bin - first_bin + 1;
    result.stftBins = bins;
    result.stftFrequencies.resize(bins);
    for (int k = 0; k < bins; ++k)
        result.stftFrequencies[k] =
            static_cast<double>(first_bin + k) * sampleRateHz / frame_size;
    result.displayMinHz = min_hz;
    result.displayMaxHz = max_hz;

    int frames = 1 + static_cast<int>((samples.size() - frame_size) / static_cast<size_t>(hop));
    if (frames > kMaxStftFrames)
    {
        hop = std::max(hop, static_cast<int>(std::ceil(
            static_cast<double>(samples.size() - frame_size) /
            std::max(1, kMaxStftFrames - 1))));
        frames = 1 + static_cast<int>((samples.size() - frame_size) / static_cast<size_t>(hop));
    }
    frames = std::max(1, frames);
    result.stftFrames = frames;
    result.stftTimes.reserve(frames);
    result.stftMagnitudes.resize(frames * bins);

    double *input = static_cast<double *>(fftw_malloc(sizeof(double) * frame_size));
    fftw_complex *output = static_cast<fftw_complex *>(
        fftw_malloc(sizeof(fftw_complex) * (frame_size / 2 + 1)));
    if (input == nullptr || output == nullptr)
    {
        fftw_free(input);
        fftw_free(output);
        result.stftFrames = 0;
        result.stftBins = 0;
        result.stftMagnitudes.clear();
        return result;
    }
    fftw_plan plan = fftw_plan_dft_r2c_1d(frame_size, input, output, FFTW_ESTIMATE);
    if (plan == nullptr)
    {
        fftw_free(input);
        fftw_free(output);
        result.stftFrames = 0;
        result.stftBins = 0;
        result.stftMagnitudes.clear();
        return result;
    }

    bool cancelled = false;
    for (int frame = 0; frame < frames; ++frame)
    {
        if ((frame & 3) == 0 && this->computeCancelled(generation))
        {
            cancelled = true;
            break;
        }
        const size_t start = static_cast<size_t>(frame) * static_cast<size_t>(hop);
        double mean = 0.0;
        if (settings.removeDc)
        {
            for (int i = 0; i < frame_size; ++i)
                mean += samples[start + static_cast<size_t>(i)];
            mean /= frame_size;
        }
        double window_sum = 0.0;
        for (int i = 0; i < frame_size; ++i)
        {
            const double window = WindowValue(settings.window, i, frame_size);
            input[i] = (samples[start + static_cast<size_t>(i)] - mean) * window;
            window_sum += window;
        }
        if (window_sum <= 0.0)
            window_sum = 1.0;
        fftw_execute(plan);
        result.stftTimes.push_back((static_cast<double>(start) + frame_size * 0.5) / sampleRateHz);
        for (int k = 0; k < bins; ++k)
        {
            const int bin = first_bin + k;
            const double magnitude =
                std::sqrt(output[bin][0] * output[bin][0] + output[bin][1] * output[bin][1]) /
                (window_sum * 0.5);
            const double gain = (bin == 0 || bin == frame_size / 2) ? 1.0 : 2.0;
            const float value = static_cast<float>(magnitude * gain);
            result.stftMagnitudes[frame * bins + k] = value;
            result.stftMaxMagnitude = std::max(result.stftMaxMagnitude, static_cast<double>(value));
        }
    }

    fftw_destroy_plan(plan);
    fftw_free(input);
    fftw_free(output);
    if (cancelled)
    {
        result.stftFrames = 0;
        result.stftBins = 0;
        result.stftTimes.clear();
        result.stftMagnitudes.clear();
    }
    return result;
}

QSize beamedge::client::SpectrumWidget::sizeHint() const
{
    return QSize(640, 220);
}

QSize beamedge::client::SpectrumWidget::minimumSizeHint() const
{
    return QSize(320, 150);
}

QRect beamedge::client::SpectrumWidget::plotRect() const
{
    return this->plotRectForSize(this->size());
}

QRect beamedge::client::SpectrumWidget::plotRectForSize(const QSize &size) const
{
    return QRect(72, 34, std::max(80, size.width() - 92),
                 std::max(40, size.height() - 64));
}

bool beamedge::client::SpectrumWidget::effectiveFrequencyRange(
    const Result &result, double *minHz, double *maxHz) const
{
    if (minHz == nullptr || maxHz == nullptr)
        return false;
    const double full_min = result.displayMinHz;
    const double full_max = result.displayMaxHz > 0.0
                                ? result.displayMaxHz
                                : result.sampleRateHz / 2.0;
    if (!(full_max > full_min))
        return false;
    if (this->frequencyZoomActive_)
    {
        const double zoom_min = std::max(full_min, std::min(this->frequencyZoomMinHz_, full_max));
        const double zoom_max = std::max(full_min, std::min(this->frequencyZoomMaxHz_, full_max));
        const double minimum_span = std::max(1e-9, (full_max - full_min) * 1e-9);
        if (zoom_max - zoom_min > minimum_span)
        {
            const int count = std::min(result.frequencies.size(), result.magnitudes.size());
            const auto begin = result.frequencies.constBegin();
            const auto end = begin + count;
            if (count > 0 &&
                std::lower_bound(begin, end, zoom_min) !=
                    std::upper_bound(begin, end, zoom_max))
            {
                *minHz = zoom_min;
                *maxHz = zoom_max;
                return true;
            }
        }
    }
    *minHz = full_min;
    *maxHz = full_max;
    return true;
}

int beamedge::client::SpectrumWidget::nearestBin(const Result &result, double frequencyHz)
{
    const int count = std::min(result.frequencies.size(), result.magnitudes.size());
    if (count <= 0)
        return -1;
    const auto begin = result.frequencies.constBegin();
    const auto end = begin + count;
    const auto it = std::lower_bound(begin, end, frequencyHz);
    if (it == begin)
        return 0;
    if (it == end)
        return count - 1;
    const int index = static_cast<int>(it - begin);
    const double high_diff = std::abs(result.frequencies.at(index) - frequencyHz);
    const double low_diff = std::abs(frequencyHz - result.frequencies.at(index - 1));
    return low_diff <= high_diff ? index - 1 : index;
}

int beamedge::client::SpectrumWidget::visibleBinAtX(
    const QRect &plot, const Result &result, double minHz, double maxHz, int x) const
{
    const int count = std::min(result.frequencies.size(), result.magnitudes.size());
    if (count <= 0 || !(maxHz > minHz) || plot.width() <= 0)
        return -1;
    const auto begin = result.frequencies.constBegin();
    const auto end = begin + count;
    const int first_visible = static_cast<int>(
        std::lower_bound(begin, end, minHz) - begin);
    const int last_visible = static_cast<int>(
        std::upper_bound(begin, end, maxHz) - begin) - 1;
    if (last_visible < first_visible)
        return -1;
    const double fraction = std::clamp(
        static_cast<double>(x - plot.left()) / std::max(1, plot.width()),
        0.0, 1.0);
    const int nearest = nearestBin(result, minHz + fraction * (maxHz - minHz));
    if (nearest < 0)
        return -1;
    return std::clamp(nearest, first_visible, last_visible);
}

double beamedge::client::SpectrumWidget::frequencyToX(
    const QRect &plot, double minHz, double frequencySpan, double frequencyHz) const
{
    const double span = std::max(1e-9, frequencySpan);
    const double ratio = (frequencyHz - minHz) / span;
    return plot.left() + ratio * std::max(1, plot.width());
}

QRect beamedge::client::SpectrumWidget::stftHeatRect() const
{
    QRect heat = this->plotRect();
    if (heat.width() > 180)
        heat.setWidth(heat.width() - 68);
    return heat;
}

bool beamedge::client::SpectrumWidget::stftMode() const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    return this->settings_.displayMode == SpectrumDisplayMode::Stft;
}

int beamedge::client::SpectrumWidget::stftMeasureCursorAt(const QPoint &position) const
{
    const QRect heat = this->stftHeatRect();
    if (!heat.contains(position))
        return 0;
    const int ax = heat.left() + qRound(this->stftCursorA_ * std::max(1, heat.width() - 1));
    const int bx = heat.left() + qRound(this->stftCursorB_ * std::max(1, heat.width() - 1));
    if (qAbs(position.x() - ax) <= 6)
        return 1;
    if (qAbs(position.x() - bx) <= 6)
        return 2;
    return 0;
}

void beamedge::client::SpectrumWidget::drawStftMeasureCursors(QPainter &painter,
                                                           const QRect &heat)
{
    if (heat.width() <= 1)
        return;
    const auto draw_one = [&](double fraction, const QColor &color,
                              const QString &label, bool active)
    {
        const int x = heat.left() +
                      qRound(fraction * std::max(1, heat.width() - 1));
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(QPen(active ? color.lighter(145) : color,
                            active ? 2.4 : 1.2, Qt::DashLine));
        painter.drawLine(x, heat.top(), x, heat.bottom());
        const QRectF label_rect(x - (active ? 12 : 9), heat.top() + 2,
                                active ? 24 : 18, active ? 18 : 16);
        painter.setPen(Qt::NoPen);
        painter.setBrush(active ? color.lighter(120) : color);
        painter.drawRoundedRect(label_rect, 2, 2);
        if (active)
        {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor(255, 255, 255, 210), 1.0));
            painter.drawRoundedRect(label_rect.adjusted(-1.5, -1.5, 1.5, 1.5), 3, 3);
        }
        painter.setPen(QColor(26, 26, 26));
        painter.setFont(this->font());
        painter.drawText(label_rect, Qt::AlignCenter, label);
        painter.setBrush(Qt::NoBrush);
    };
    const bool a_active = this->stftMeasureDrag_ == 1 ||
                          (this->stftMeasureDrag_ == 0 && this->stftMeasureHover_ == 1);
    const bool b_active = this->stftMeasureDrag_ == 2 ||
                          (this->stftMeasureDrag_ == 0 && this->stftMeasureHover_ == 2);
    draw_one(this->stftCursorA_, kStftA, QStringLiteral("A"), a_active);
    draw_one(this->stftCursorB_, kStftB, QStringLiteral("B"), b_active);
}

int beamedge::client::SpectrumWidget::spectrumMeasureCursorAt(const QPoint &position) const
{
    const QRect plot = this->plotRect();
    if (!plot.contains(position))
        return 0;
    const int ax = plot.left() + qRound(this->spectrumCursorA_ * std::max(1, plot.width() - 1));
    const int bx = plot.left() + qRound(this->spectrumCursorB_ * std::max(1, plot.width() - 1));
    if (qAbs(position.x() - ax) <= 6)
        return 1;
    if (qAbs(position.x() - bx) <= 6)
        return 2;
    return 0;
}

void beamedge::client::SpectrumWidget::drawSpectrumMeasureCursors(
    QPainter &painter, const QRect &plot, const Result &result, bool powerDb,
    double minFrequency, double frequencySpan)
{
    if (plot.width() <= 1 || result.magnitudes.isEmpty())
        return;

    const double cursor_a = std::clamp(this->spectrumCursorA_, 0.0, 1.0);
    const double cursor_b = std::clamp(this->spectrumCursorB_, 0.0, 1.0);
    const int ax = plot.left() + qRound(cursor_a * std::max(1, plot.width() - 1));
    const int bx = plot.left() + qRound(cursor_b * std::max(1, plot.width() - 1));
    const QColor color_a(255, 159, 67);
    const QColor color_b(179, 136, 255);

    const auto draw_one = [&](int x, const QColor &color, const QString &label, bool active)
    {
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(QPen(active ? color.lighter(145) : color,
                            active ? 2.4 : 1.2, Qt::DashLine));
        painter.drawLine(x, plot.top(), x, plot.bottom());
        const QRectF label_rect(x - (active ? 12 : 9), plot.top() + 2,
                                active ? 24 : 18, active ? 18 : 16);
        painter.setPen(Qt::NoPen);
        painter.setBrush(active ? color.lighter(120) : color);
        painter.drawRoundedRect(label_rect, 2, 2);
        if (active)
        {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor(255, 255, 255, 210), 1.0));
            painter.drawRoundedRect(label_rect.adjusted(-1.5, -1.5, 1.5, 1.5), 3, 3);
        }
        painter.setPen(QColor(26, 26, 26));
        painter.setFont(this->font());
        painter.drawText(label_rect, Qt::AlignCenter, label);
        painter.setBrush(Qt::NoBrush);
    };
    const bool a_active = this->spectrumMeasureDrag_ == 1 ||
                          (this->spectrumMeasureDrag_ == 0 && this->spectrumMeasureHover_ == 1);
    const bool b_active = this->spectrumMeasureDrag_ == 2 ||
                          (this->spectrumMeasureDrag_ == 0 && this->spectrumMeasureHover_ == 2);
    draw_one(ax, color_a, QStringLiteral("A"), a_active);
    draw_one(bx, color_b, QStringLiteral("B"), b_active);

    const int bins = std::min(result.frequencies.size(), result.magnitudes.size());
    if (bins <= 0)
        return;
    const double max_frequency = minFrequency + frequencySpan;
    int bin_a = this->visibleBinAtX(plot, result, minFrequency, max_frequency, ax);
    int bin_b = this->visibleBinAtX(plot, result, minFrequency, max_frequency, bx);
    if (bin_a < 0)
        bin_a = 0;
    if (bin_b < 0)
        bin_b = bins - 1;
    const int first_bin = std::min(bin_a, bin_b);
    const int last_bin = std::max(bin_a, bin_b);
    double band_power = 0.0;
    for (int bin = first_bin; bin <= last_bin; ++bin)
        band_power += result.magnitudes[bin] * result.magnitudes[bin];

    const double frequency_a = result.frequencies.value(bin_a, minFrequency);
    const double frequency_b = result.frequencies.value(bin_b, max_frequency);
    const double delta_frequency = std::abs(frequency_b - frequency_a);
    const double bin_step =
        bins > 1 ? std::abs(result.frequencies.value(1) - result.frequencies.value(0))
                 : 0.0;
    const double power_db = 10.0 * std::log10(std::max(1e-24, band_power));
    const double rms = std::sqrt(std::max(0.0, band_power * 0.5));

    const QString line1 = QStringLiteral("A=%1 Hz  B=%2 Hz  Δf=%3 Hz")
                               .arg(FormatFrequency(frequency_a, bin_step),
                                    FormatFrequency(frequency_b, bin_step),
                                    FormatFrequency(delta_frequency, bin_step));
    const QString line2 = powerDb
                              ? QStringLiteral("P=%1 dB  RMS=%2").arg(power_db, 0, 'f', 1).arg(rms, 0, 'f', 4)
                              : QStringLiteral("P=%1  RMS=%2").arg(band_power, 0, 'e', 3).arg(rms, 0, 'f', 4);
    const QFontMetrics metrics(this->font());
    const int width = std::max(metrics.horizontalAdvance(line1),
                               metrics.horizontalAdvance(line2)) + 18;
    const int height = metrics.height() * 2 + 12;
    int x = plot.left() + 8;
    if (x + width > plot.right() - 4)
        x = std::max(plot.left() + 4, plot.right() - width - 4);
    const QRectF box(x, plot.top() + 8, width, height);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(20, 20, 20, 215));
    painter.drawRoundedRect(box, 4, 4);
    painter.setPen(QPen(color_a, 1));
    painter.drawRoundedRect(box, 4, 4);
    painter.setPen(kText);
    painter.drawText(box.adjusted(9, 4, -9, -4), Qt::AlignLeft | Qt::AlignVCenter, line1);
    painter.drawText(box.adjusted(9, 4 + metrics.height(), -9, -4),
                     Qt::AlignLeft | Qt::AlignVCenter, line2);
}

void beamedge::client::SpectrumWidget::drawStftHover(QPainter &painter, const QRect &heat,
                                                  const Result &result, bool powerDb)
{
    if (!this->stftHoverVisible_ || !heat.contains(this->stftHoverPos_) ||
        result.stftFrames <= 0 || result.stftBins <= 0 || heat.width() <= 1 ||
        heat.height() <= 1)
        return;

    const int frame = std::clamp(
        static_cast<int>((this->stftHoverPos_.x() - heat.left()) /
                         static_cast<double>(heat.width()) * result.stftFrames),
        0, result.stftFrames - 1);
    const int bin = std::clamp(
        static_cast<int>((heat.bottom() - this->stftHoverPos_.y()) /
                         static_cast<double>(heat.height()) * result.stftBins),
        0, result.stftBins - 1);
    const double time = result.stftStartSeconds + result.stftTimes.value(frame, 0.0);
    const double frequency = result.stftFrequencies.value(bin, 0.0);
    const double bin_step =
        result.stftBins > 1
            ? std::abs(result.stftFrequencies.value(1) - result.stftFrequencies.value(0))
            : 0.0;
    const double magnitude = result.stftMagnitudes.value(frame * result.stftBins + bin, 0.0f);
    const QString value_text = powerDb
                                   ? QStringLiteral("%1 dB").arg(
                                         20.0 * std::log10(std::max(1e-12, magnitude)), 0, 'f', 1)
                                   : QString::number(magnitude, 'e', 2);
    const QString text = QStringLiteral("t=%1 s  f=%2 Hz  A=%3")
                             .arg(time, 0, 'f', 3)
                             .arg(FormatFrequency(frequency, bin_step), value_text);

    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(230, 230, 230, 150), 1.0, Qt::DashLine));
    painter.drawLine(this->stftHoverPos_.x(), heat.top(),
                     this->stftHoverPos_.x(), heat.bottom());
    painter.drawLine(heat.left(), this->stftHoverPos_.y(),
                     heat.right(), this->stftHoverPos_.y());

    const QFontMetrics metrics(this->font());
    const int width = metrics.horizontalAdvance(text) + 16;
    const int height = metrics.height() + 10;
    int x = this->stftHoverPos_.x() + 10;
    if (x + width > heat.right() - 4)
        x = this->stftHoverPos_.x() - width - 10;
    x = std::max(heat.left() + 4, x);
    int y = this->stftHoverPos_.y() - height - 8;
    if (y < heat.top() + 4)
        y = this->stftHoverPos_.y() + 8;
    const QRectF box(x, y, width, height);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(20, 20, 20, 225));
    painter.drawRoundedRect(box, 4, 4);
    painter.setPen(QPen(QColor(230, 230, 230, 120), 1));
    painter.drawRoundedRect(box, 4, 4);
    painter.setPen(kText);
    painter.drawText(box, Qt::AlignCenter, text);
}

void beamedge::client::SpectrumWidget::repaintSpectrumCursor(int oldX, int newX)
{
    const QRect plot = this->plotRect();
    if (plot.width() <= 0)
        return;
    QRegion region;
    const auto add_line = [&](int x)
    {
        if (x >= plot.left() && x <= plot.right())
        {
            region += QRect(x - 4, plot.top(), 9, plot.height());
            const int left = std::max(plot.left(), x - 340);
            const int right = std::min(plot.right(), x + 340);
            region += QRect(left, plot.top(), right - left, 34);
        }
    };
    add_line(oldX);
    add_line(newX);
    this->update(region);
}

void beamedge::client::SpectrumWidget::repaintSpectrumMeasureCursors(
    int oldAX, int newAX, int oldBX, int newBX)
{
    const QRect plot = this->plotRect();
    if (plot.width() <= 0)
        return;
    QRegion region(QRect(plot.left(), plot.top(),
                         std::min(plot.width(), 620), 86));
    const auto add_line = [&](int x)
    {
        if (x >= plot.left() && x <= plot.right())
            region += QRect(x - 4, plot.top(), 9, plot.height());
    };
    add_line(oldAX);
    add_line(newAX);
    add_line(oldBX);
    add_line(newBX);
    this->update(region);
}

void beamedge::client::SpectrumWidget::mousePressEvent(QMouseEvent *event)
{
    if (this->stftMode())
    {
        if (event->button() == Qt::LeftButton)
        {
            const QRect heat = this->stftHeatRect();
            const QPoint position = event->position().toPoint();
            if (heat.contains(position) && this->stftMeasureCursorsVisible_)
            {
                const int hit = this->stftMeasureCursorAt(position);
                if (hit != 0)
                {
                    this->stftMeasureDrag_ = hit;
                    this->stftMeasureHover_ = hit;
                    this->setCursor(Qt::SplitHCursor);
                    this->update();
                    event->accept();
                    return;
                }
            }
        }
        QWidget::mousePressEvent(event);
        return;
    }
    const QRect plot = this->plotRect();
    const QPoint position = event->position().toPoint();
    if (event->button() == Qt::LeftButton && plot.contains(position))
    {
        if (this->spectrumMeasureCursorsVisible_)
        {
            const int hit = this->spectrumMeasureCursorAt(position);
            if (hit != 0)
            {
                this->spectrumMeasureDrag_ = hit;
                this->spectrumMeasureHover_ = hit;
                this->setCursor(Qt::SplitHCursor);
                this->update();
                event->accept();
                return;
            }
        }
        if (this->rangeSelectionEnabled_)
        {
            this->selecting_ = true;
            this->selectionAnchorX_ =
                std::max(plot.left(), std::min(plot.right(), position.x()));
            this->selectionCurrentX_ = this->selectionAnchorX_;
            this->cursorVisible_ = false;
            this->cursorDragging_ = false;
            this->setCursor(Qt::CrossCursor);
            emit this->selectionStarted();
            this->update();
            event->accept();
            return;
        }
        const int old_x = this->cursorVisible_ ? this->cursorX_ : -1;
        this->cursorDragging_ = true;
        this->cursorVisible_ = true;
        this->cursorX_ = std::max(plot.left(), std::min(plot.right(), position.x()));
        this->repaintSpectrumCursor(old_x, this->cursorX_);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void beamedge::client::SpectrumWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (this->stftMode())
    {
        const QRect heat = this->stftHeatRect();
        const QPoint position = event->position().toPoint();
        this->stftHoverPos_ = position;
        this->stftHoverVisible_ = heat.contains(position);
        if (this->stftMeasureDrag_ != 0)
        {
            const double fraction = std::clamp(
                static_cast<double>(position.x() - heat.left()) /
                    std::max(1, heat.width() - 1),
                0.0, 1.0);
            if (this->stftMeasureDrag_ == 1)
                this->stftCursorA_ = fraction;
            else
                this->stftCursorB_ = fraction;
            this->stftMeasureHover_ = this->stftMeasureDrag_;
            this->update();
            event->accept();
            return;
        }
        this->stftMeasureHover_ = this->stftMeasureCursorsVisible_
                                      ? this->stftMeasureCursorAt(position)
                                      : 0;
        if (this->stftMeasureHover_ != 0)
            this->setCursor(Qt::SplitHCursor);
        else
            this->unsetCursor();
        this->update();
        QWidget::mouseMoveEvent(event);
        return;
    }
    const QRect plot = this->plotRect();
    const QPoint position = event->position().toPoint();
    const int x = position.x();
    if (this->spectrumMeasureDrag_ != 0)
    {
        const int old_ax = plot.left() + qRound(
            this->spectrumCursorA_ * std::max(1, plot.width() - 1));
        const int old_bx = plot.left() + qRound(
            this->spectrumCursorB_ * std::max(1, plot.width() - 1));
        const double fraction = std::clamp(
            static_cast<double>(x - plot.left()) / std::max(1, plot.width() - 1),
            0.0, 1.0);
        if (this->spectrumMeasureDrag_ == 1)
            this->spectrumCursorA_ = fraction;
        else
            this->spectrumCursorB_ = fraction;
        this->spectrumMeasureHover_ = this->spectrumMeasureDrag_;
        const int new_ax = plot.left() + qRound(
            this->spectrumCursorA_ * std::max(1, plot.width() - 1));
        const int new_bx = plot.left() + qRound(
            this->spectrumCursorB_ * std::max(1, plot.width() - 1));
        this->repaintSpectrumMeasureCursors(old_ax, new_ax, old_bx, new_bx);
        event->accept();
        return;
    }
    if (this->selecting_)
    {
        this->selectionCurrentX_ =
            std::max(plot.left(), std::min(plot.right(), x));
        this->update();
        event->accept();
        return;
    }
    const int previous_hover = this->spectrumMeasureHover_;
    this->spectrumMeasureHover_ = this->spectrumMeasureCursorsVisible_
                                      ? this->spectrumMeasureCursorAt(position)
                                      : 0;
    if (this->spectrumMeasureHover_ != 0)
    {
        this->setCursor(Qt::SplitHCursor);
        if (previous_hover != this->spectrumMeasureHover_)
        {
            const int ax = plot.left() + qRound(
                this->spectrumCursorA_ * std::max(1, plot.width() - 1));
            const int bx = plot.left() + qRound(
                this->spectrumCursorB_ * std::max(1, plot.width() - 1));
            this->repaintSpectrumMeasureCursors(ax, ax, bx, bx);
        }
        QWidget::mouseMoveEvent(event);
        return;
    }
    this->unsetCursor();
    if (this->cursorDragging_)
    {
        this->cursorX_ = std::max(plot.left(), std::min(plot.right(), x));
        this->cursorVisible_ = true;
        this->update();
        event->accept();
        return;
    }
    const int old_x = this->cursorVisible_ ? this->cursorX_ : -1;
    if (plot.contains(position))
    {
        this->cursorX_ = x;
        this->cursorVisible_ = true;
    }
    else if (this->cursorVisible_)
    {
        this->cursorVisible_ = false;
    }
    const int new_x = this->cursorVisible_ ? this->cursorX_ : -1;
    if (old_x != new_x || this->cursorVisible_)
        this->update();
    QWidget::mouseMoveEvent(event);
}

void beamedge::client::SpectrumWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (this->stftMode())
    {
        if (event->button() == Qt::LeftButton && this->stftMeasureDrag_ != 0)
        {
            this->stftMeasureDrag_ = 0;
            this->stftMeasureHover_ =
                this->stftMeasureCursorsVisible_
                    ? this->stftMeasureCursorAt(event->position().toPoint())
                    : 0;
            if (this->stftMeasureHover_ != 0)
                this->setCursor(Qt::SplitHCursor);
            else
                this->unsetCursor();
            this->update();
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
        return;
    }
    if (event->button() == Qt::LeftButton && this->spectrumMeasureDrag_ != 0)
    {
        this->spectrumMeasureDrag_ = 0;
        this->spectrumMeasureHover_ =
            this->spectrumMeasureCursorsVisible_
                ? this->spectrumMeasureCursorAt(event->position().toPoint())
                : 0;
        if (this->spectrumMeasureHover_ != 0)
            this->setCursor(Qt::SplitHCursor);
        else
            this->unsetCursor();
        this->update();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && this->selecting_)
    {
        const QRect plot = this->plotRect();
        const QPoint position = event->position().toPoint();
        const int anchor_x = std::max(plot.left(), std::min(plot.right(), this->selectionAnchorX_));
        this->selectionCurrentX_ = std::max(plot.left(), std::min(plot.right(), position.x()));
        const int current_x = this->selectionCurrentX_;
        this->selecting_ = false;
        this->unsetCursor();
        if (qAbs(current_x - anchor_x) >= 3)
        {
            std::shared_ptr<const Result> snapshot;
            bool has_data = false;
            {
                std::lock_guard<std::mutex> lock(this->mutex_);
                snapshot = this->result_;
                has_data = this->hasData_;
            }
            if (has_data && snapshot && !snapshot->frequencies.isEmpty())
            {
                double view_min = 0.0;
                double view_max = 0.0;
                if (this->effectiveFrequencyRange(*snapshot, &view_min, &view_max))
                {
                    const double full_max = snapshot->displayMaxHz > 0.0
                                                ? snapshot->displayMaxHz
                                                : snapshot->sampleRateHz / 2.0;
                    const double span = std::max(1e-9, view_max - view_min);
                    const double left_fraction = static_cast<double>(
                        std::min(anchor_x, current_x) - plot.left()) /
                        std::max(1, plot.width());
                    const double right_fraction = static_cast<double>(
                        std::max(anchor_x, current_x) - plot.left()) /
                        std::max(1, plot.width());
                    double zoom_min = view_min + std::clamp(left_fraction, 0.0, 1.0) * span;
                    double zoom_max = view_min + std::clamp(right_fraction, 0.0, 1.0) * span;
                    zoom_min = std::clamp(zoom_min, snapshot->displayMinHz, full_max);
                    zoom_max = std::clamp(zoom_max, snapshot->displayMinHz, full_max);
                    if (zoom_max > zoom_min)
                    {
                        const int count = std::min(snapshot->frequencies.size(),
                                                   snapshot->magnitudes.size());
                        const auto begin = snapshot->frequencies.constBegin();
                        const auto end = begin + count;
                        const int first = static_cast<int>(
                            std::lower_bound(begin, end, zoom_min) - begin);
                        const int after_last = static_cast<int>(
                            std::upper_bound(begin, end, zoom_max) - begin);
                        if (first >= after_last && count > 0)
                        {
                            const int nearest = this->nearestBin(
                                *snapshot, 0.5 * (zoom_min + zoom_max));
                            const int bin = std::clamp(nearest, 0, count - 1);
                            const double spacing =
                                count > 1
                                    ? std::abs(snapshot->frequencies.value(
                                                    std::min(bin + 1, count - 1)) -
                                               snapshot->frequencies.value(
                                                    std::max(bin - 1, 0))) /
                                          std::max(1, std::min(bin + 1, count - 1) -
                                                          std::max(bin - 1, 0))
                                    : 0.0;
                            const double half = std::max(0.5, spacing * 0.5);
                            zoom_min = std::max(snapshot->displayMinHz,
                                                snapshot->frequencies.at(bin) - half);
                            zoom_max = std::min(full_max,
                                                snapshot->frequencies.at(bin) + half);
                        }
                        if (zoom_max > zoom_min)
                        {
                            if (this->frequencyZoomActive_)
                            {
                                this->frequencyZoomHistory_.emplace_back(
                                    this->frequencyZoomMinHz_,
                                    this->frequencyZoomMaxHz_);
                            }
                            this->frequencyZoomActive_ = true;
                            this->frequencyZoomMinHz_ = zoom_min;
                            this->frequencyZoomMaxHz_ = zoom_max;
                            emit this->frequencyRangeSelected(zoom_min, zoom_max);
                            emit this->frequencyZoomChanged();
                        }
                    }
                }
            }
        }
        this->update();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && this->cursorDragging_)
    {
        this->cursorDragging_ = false;
        this->update();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void beamedge::client::SpectrumWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && !this->stftMode() &&
        this->frequencyZoomActive_)
    {
        this->resetFrequencyZoom();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void beamedge::client::SpectrumWidget::leaveEvent(QEvent *event)
{
    if (this->stftMode())
    {
        this->stftHoverVisible_ = false;
        if (this->stftMeasureDrag_ == 0)
        {
            this->stftMeasureHover_ = 0;
            this->unsetCursor();
        }
        this->update();
        QWidget::leaveEvent(event);
        return;
    }
    if (this->spectrumMeasureDrag_ == 0)
    {
        this->spectrumMeasureHover_ = 0;
        this->unsetCursor();
        if (this->spectrumMeasureCursorsVisible_)
        {
            const QRect plot = this->plotRect();
            const int ax = plot.left() + qRound(
                this->spectrumCursorA_ * std::max(1, plot.width() - 1));
            const int bx = plot.left() + qRound(
                this->spectrumCursorB_ * std::max(1, plot.width() - 1));
            this->repaintSpectrumMeasureCursors(ax, ax, bx, bx);
        }
    }
    if (!this->cursorDragging_ && !this->selecting_)
    {
        this->cursorVisible_ = false;
        this->update();
    }
    QWidget::leaveEvent(event);
}

void beamedge::client::SpectrumWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    this->paintScene(painter, this->size(), true);
}

void beamedge::client::SpectrumWidget::paintScene(QPainter &painter, const QSize &size,
                                               bool drawCursor)
{
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath background;
    background.addRoundedRect(QRectF(QPoint(0, 0), size).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
    painter.fillPath(background, kBackground);

    std::shared_ptr<const Result> result_snapshot;
    bool has_data = false;
    QString status_message;
    SpectrumDisplayMode mode = SpectrumDisplayMode::Spectrum;
    bool spectrum_power_db = false;
    bool stft_power_db = true;
    quint64 result_generation = 0;
    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        result_snapshot = this->result_;
        has_data = this->hasData_;
        status_message = this->statusMessage_;
        mode = this->settings_.displayMode;
        spectrum_power_db = this->settings_.spectrumPowerDb;
        stft_power_db = this->settings_.stftPowerDb;
        result_generation = this->resultGeneration_;
    }
    const Result &result = *result_snapshot;

    const QString title = mode == SpectrumDisplayMode::Stft ? I18N("时频图") : I18N("频谱");
    painter.setPen(kText);
    painter.drawText(QRect(16, 8, size.width() - 32, 20), Qt::AlignLeft | Qt::AlignVCenter,
                     title);
    if (mode == SpectrumDisplayMode::Stft && !this->stftInfoText_.isEmpty())
    {
        const QFontMetrics metrics(painter.font());
        const int info_x = 16 + metrics.horizontalAdvance(title) + 18;
        painter.setPen(kAxis);
        painter.drawText(QRect(info_x, 8, size.width() - info_x - 16, 20),
                         Qt::AlignLeft | Qt::AlignVCenter, this->stftInfoText_);
    }

    if (!has_data ||
        (mode == SpectrumDisplayMode::Stft
             ? (!result.stft || result.stftFrames <= 0 || result.stftBins <= 0)
             : result.magnitudes.isEmpty()))
    {
        painter.setPen(kAxis);
        painter.drawText(QRect(0, 36, size.width(), size.height() - 36),
                         Qt::AlignCenter,
                         status_message.isEmpty() ? I18N("等待波形数据...") : status_message);
        return;
    }

    if (mode == SpectrumDisplayMode::Stft && result.stft)
    {
        const QRect plot = this->plotRectForSize(size);
        QRect heat = plot;
        const bool show_bar = plot.width() > 180;
        if (show_bar)
            heat.setWidth(plot.width() - 68);

        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.fillRect(heat, kPlotBackground);

        const int cols = std::max(1, result.stftFrames);
        const int rows = std::max(1, result.stftBins);
        const double maximum = result.stftMaxMagnitude > 0.0
                                   ? result.stftMaxMagnitude
                                   : 1.0;
        const double max_db = 20.0 * std::log10(std::max(1e-12, maximum));
        const double floor_db = max_db - 60.0;
        QImage image(cols, rows, QImage::Format_RGB32);
        for (int frame = 0; frame < cols; ++frame)
        {
            for (int bin = 0; bin < rows; ++bin)
            {
                const float value = result.stftMagnitudes.value(frame * rows + bin, 0.0f);
                double normalized = 0.0;
                if (stft_power_db)
                {
                    const double value_db =
                        20.0 * std::log10(std::max(1e-12, static_cast<double>(value)));
                    normalized =
                        std::max(0.0, std::min(1.0, (value_db - floor_db) / 60.0));
                }
                else
                {
                    normalized =
                        std::max(0.0, std::min(1.0, value / maximum));
                }
                image.setPixelColor(frame, rows - 1 - bin, StftColor(normalized));
            }
        }
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(heat, image);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, false);

        const double max_frequency = result.displayMaxHz > 0.0
                                         ? result.displayMaxHz
                                         : result.sampleRateHz / 2.0;
        const double min_frequency =
            std::clamp(result.displayMinHz, 0.0, max_frequency);
        const double frequency_span = std::max(1e-9, max_frequency - min_frequency);
        const double frequency_tick_step = frequency_span / 4.0;
        const double time_tick_step = result.stftDurationSeconds / 4.0;
        painter.setPen(QPen(kGrid, 1));
        painter.drawRect(heat);
        for (int i = 0; i <= 4; ++i)
        {
            const int y = heat.top() + heat.height() * i / 4;
            painter.setPen(kAxis);
            QString frequency_text = FormatFrequency(
                min_frequency + frequency_span * (4 - i) / 4.0,
                frequency_tick_step);
            if (i == 0)
                frequency_text += QStringLiteral(" Hz");
            painter.drawText(QRect(2, y - 9, heat.left() - 8, 18),
                             Qt::AlignRight | Qt::AlignVCenter,
                             frequency_text);
            const int x = heat.left() + heat.width() * i / 4;
            painter.drawText(QRect(x - 48, heat.bottom() + 4, 96, 16),
                             Qt::AlignHCenter | Qt::AlignTop,
                             QStringLiteral("%1 s").arg(FormatTimeAxis(
                                 result.stftStartSeconds +
                                     result.stftDurationSeconds * i / 4.0,
                                 time_tick_step)));
        }

        if (show_bar)
        {
            const QRect bar(heat.right() + 12, heat.top(), 14, heat.height());
            for (int y = 0; y < bar.height(); ++y)
            {
                const double t = 1.0 - static_cast<double>(y) /
                                           std::max(1, bar.height() - 1);
                painter.setPen(StftColor(t));
                painter.drawLine(bar.left(), bar.top() + y, bar.right() - 1, bar.top() + y);
            }
            painter.setPen(QPen(kGrid, 1));
            painter.drawRect(bar);
            painter.setPen(kAxis);
            if (stft_power_db)
            {
                painter.drawText(QRect(bar.right() + 4, bar.top() - 8, 70, 16),
                                 Qt::AlignLeft | Qt::AlignVCenter,
                                 QStringLiteral("%1 dB").arg(max_db, 0, 'f', 1));
                painter.drawText(QRect(bar.right() + 4, bar.bottom() - 8, 70, 16),
                                 Qt::AlignLeft | Qt::AlignVCenter,
                                 QStringLiteral("%1 dB").arg(floor_db, 0, 'f', 1));
            }
            else
            {
                painter.drawText(QRect(bar.right() + 4, bar.top() - 8, 60, 16),
                                 Qt::AlignLeft | Qt::AlignVCenter,
                                 QString::number(maximum, 'e', 1));
                painter.drawText(QRect(bar.right() + 4, bar.bottom() - 8, 60, 16),
                                 Qt::AlignLeft | Qt::AlignVCenter,
                                 QStringLiteral("0"));
            }
        }
        if (drawCursor && this->stftMeasureCursorsVisible_)
        {
            this->drawStftMeasureCursors(painter, heat);
            const double delta_seconds =
                std::abs(this->stftCursorB_ - this->stftCursorA_) *
                result.stftDurationSeconds;
            const int delta_decimals = std::clamp(
                std::max(3, static_cast<int>(std::ceil(
                                -std::log10(std::max(1e-9, delta_seconds)) - 1e-9))),
                3, 6);
            const QString delta_text =
                QStringLiteral("Δt=%1 s").arg(delta_seconds, 0, 'f', delta_decimals);
            painter.setPen(kAxis);
            painter.setFont(this->font());
            painter.drawText(QRect(0, 6, size.width() - 16, 18),
                             Qt::AlignRight | Qt::AlignVCenter, delta_text);
        }
        if (drawCursor)
            this->drawStftHover(painter, heat, result, stft_power_db);
        return;
    }

    const QRect plot = this->plotRectForSize(size);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.fillRect(plot, kPlotBackground);

    const auto to_display_value = [spectrum_power_db](double magnitude)
    {
        return spectrum_power_db
                   ? 20.0 * std::log10(std::max(1e-12, magnitude))
                   : magnitude;
    };

    double max_magnitude = *std::max_element(result.magnitudes.begin(), result.magnitudes.end());
    if (!std::isfinite(max_magnitude) || max_magnitude <= 0.0)
        max_magnitude = 1.0;
    double max_value = 0.0;
    double min_value = 0.0;
    if (spectrum_power_db)
    {
        const double max_db = 20.0 * std::log10(std::max(1e-12, max_magnitude));
        max_value = max_db + 3.0;
        min_value = max_db - 100.0;
    }
    else
    {
        max_value = max_magnitude * 1.05;
        min_value = 0.0;
    }
    const double value_span = std::max(1e-12, max_value - min_value);

    const double display_max_frequency = result.displayMaxHz > 0.0
                                             ? result.displayMaxHz
                                             : result.sampleRateHz / 2.0;
    double min_frequency = std::clamp(result.displayMinHz, 0.0, display_max_frequency);
    double max_frequency = display_max_frequency;
    if (!this->effectiveFrequencyRange(result, &min_frequency, &max_frequency))
    {
        min_frequency = std::clamp(result.displayMinHz, 0.0, display_max_frequency);
        max_frequency = display_max_frequency;
    }
    const double frequency_span = std::max(1e-9, max_frequency - min_frequency);

    painter.setPen(QPen(kGrid, 1));
    for (int i = 0; i <= 4; ++i)
    {
        const int y = plot.top() + plot.height() * i / 4;
        painter.drawLine(plot.left(), y, plot.right(), y);
        const double value = max_value - (max_value - min_value) * i / 4.0;
        painter.setPen(kAxis);
        const QString label = spectrum_power_db
                                  ? QStringLiteral("%1 dB").arg(value, 0, 'f', 0)
                                  : QString::number(value, 'e', 1);
        painter.drawText(QRect(2, y - 9, plot.left() - 8, 18),
                         Qt::AlignRight | Qt::AlignVCenter, label);
        painter.setPen(QPen(kGrid, 1));
    }
    painter.setPen(kAxis);
    const double frequency_tick_step = frequency_span / 4.0;
    for (int i = 0; i <= 4; ++i)
    {
        const int x = plot.left() + plot.width() * i / 4;
        painter.setPen(QPen(kGrid, 1));
        painter.drawLine(x, plot.top(), x, plot.bottom());
        painter.setPen(kAxis);
        painter.drawText(QRect(x - 40, plot.bottom() + 4, 80, 16),
                         Qt::AlignHCenter | Qt::AlignTop,
                         FormatFrequency(min_frequency + frequency_span * i / 4.0,
                                         frequency_tick_step));
    }

    const int bins = std::min(result.frequencies.size(), result.magnitudes.size());
    const int columns = std::max(1, plot.width());
    QPainterPath curve;
    bool started = false;
    std::vector<QPointF> bin_points;
    if (bins > 0)
    {
        const auto freqs_begin = result.frequencies.constBegin();
        const auto freqs_end = freqs_begin + bins;
        int begin = static_cast<int>(
            std::lower_bound(freqs_begin, freqs_end, min_frequency) - freqs_begin);
        int end = static_cast<int>(
            std::upper_bound(freqs_begin, freqs_end, max_frequency) - freqs_begin);
        if (begin > 0)
            --begin;
        if (end < bins)
            ++end;
        const int visible_bins = std::max(0, end - begin);
        const bool aggregate = visible_bins > columns * 2;
        const auto to_y = [&](double magnitude)
        {
            const double clamped = std::max(
                min_value, std::min(max_value, to_display_value(magnitude)));
            return plot.bottom() - plot.height() * (clamped - min_value) / value_span;
        };
        if (aggregate)
        {
            std::vector<double> peaks(static_cast<size_t>(columns), -1.0);
            for (int bin = begin; bin < end; ++bin)
            {
                const double x = this->frequencyToX(
                    plot, min_frequency, frequency_span, result.frequencies.at(bin));
                const int column = static_cast<int>(std::floor(
                    (x - plot.left()) / std::max(1, plot.width()) * columns));
                if (column < 0 || column >= columns)
                    continue;
                peaks[static_cast<size_t>(column)] =
                    std::max(peaks[static_cast<size_t>(column)],
                             result.magnitudes.at(bin));
            }
            for (int column = 0; column < columns; ++column)
            {
                if (peaks[static_cast<size_t>(column)] < 0.0)
                    continue;
                const double x = plot.left() +
                                 (static_cast<double>(column) + 0.5) *
                                     plot.width() / columns;
                const double y = to_y(peaks[static_cast<size_t>(column)]);
                if (!started)
                {
                    curve.moveTo(x, y);
                    started = true;
                }
                else
                {
                    curve.lineTo(x, y);
                }
            }
        }
        else
        {
            bin_points.reserve(static_cast<size_t>(std::max(0, end - begin)));
            for (int bin = begin; bin < end; ++bin)
            {
                const double x = this->frequencyToX(
                    plot, min_frequency, frequency_span, result.frequencies.at(bin));
                const double y = to_y(result.magnitudes.at(bin));
                if (!started)
                {
                    curve.moveTo(x, y);
                    started = true;
                }
                else
                {
                    curve.lineTo(x, y);
                }
                if (x >= plot.left() - 0.5 && x <= plot.right() + 0.5)
                    bin_points.emplace_back(x, y);
            }
        }
    }

    const auto draw_curve_content = [&](QPainter &target)
    {
        target.save();
        target.setClipRect(QRectF(plot.left(), plot.top(), plot.width(), plot.height()));
        target.setRenderHint(QPainter::Antialiasing, true);
        target.setPen(QPen(kCurve, 1.4));
        target.drawPath(curve);
        if (bin_points.size() > 1)
        {
            const double average_step = static_cast<double>(plot.width()) /
                                        static_cast<double>(bin_points.size() - 1);
            if (average_step >= 8.0)
            {
                target.setPen(Qt::NoPen);
                target.setBrush(kCurve);
                for (const QPointF &point : bin_points)
                {
                    if (point.x() >= plot.left() && point.x() <= plot.right())
                        target.drawEllipse(point, 2.0, 2.0);
                }
                target.setBrush(Qt::NoBrush);
            }
        }
        target.restore();
    };

    painter.setRenderHint(QPainter::Antialiasing, true);
    const bool use_curve_cache = drawCursor && size == this->size();
    if (use_curve_cache)
    {
        if (this->spectrumCurveCache_.isNull() ||
            this->spectrumCurveSize_ != size ||
            this->spectrumCurveGeneration_ != result_generation ||
            this->spectrumCurvePower_ != spectrum_power_db ||
            std::abs(this->spectrumCurveMinHz_ - min_frequency) > 1e-9 ||
            std::abs(this->spectrumCurveMaxHz_ - max_frequency) > 1e-9)
        {
            const qreal dpr = this->devicePixelRatioF();
            this->spectrumCurveCache_ = QPixmap(
                QSize(static_cast<int>(size.width() * dpr),
                      static_cast<int>(size.height() * dpr)));
            this->spectrumCurveCache_.setDevicePixelRatio(dpr);
            this->spectrumCurveCache_.fill(Qt::transparent);
            QPainter cache_painter(&this->spectrumCurveCache_);
            draw_curve_content(cache_painter);
            this->spectrumCurveSize_ = size;
            this->spectrumCurveGeneration_ = result_generation;
            this->spectrumCurvePower_ = spectrum_power_db;
            this->spectrumCurveMinHz_ = min_frequency;
            this->spectrumCurveMaxHz_ = max_frequency;
        }
        painter.drawPixmap(0, 0, this->spectrumCurveCache_);
    }
    else
    {
        draw_curve_content(painter);
    }

    if (drawCursor && this->selecting_)
    {
        this->drawFrequencySelection(painter, plot, min_frequency, frequency_span);
    }

    if (drawCursor && this->spectrumMeasureCursorsVisible_)
    {
        this->drawSpectrumMeasureCursors(painter, plot, result, spectrum_power_db,
                                         min_frequency, frequency_span);
    }

    if (drawCursor && this->cursorVisible_ && this->cursorX_ >= plot.left() &&
        this->cursorX_ <= plot.right())
    {
        const int bin = this->visibleBinAtX(plot, result, min_frequency, max_frequency,
                                            this->cursorX_);
        if (bin >= 0 && bin < bins)
        {
            const double frequency = result.frequencies.value(bin, 0.0);
            const double bin_x = std::clamp(
                this->frequencyToX(plot, min_frequency, frequency_span, frequency),
                static_cast<double>(plot.left()), static_cast<double>(plot.right()));
            const double magnitude = result.magnitudes.at(bin);
            const double display_value = to_display_value(magnitude);
            const double clamped = std::max(min_value, std::min(max_value, display_value));
            const double y = plot.bottom() - plot.height() * (clamped - min_value) / value_span;

            painter.setPen(QPen(QColor(255, 190, 80, 210), 1.0, Qt::DashLine));
            painter.drawLine(QPointF(bin_x, plot.top()),
                             QPointF(bin_x, plot.bottom()));
            painter.setPen(QPen(QColor(255, 210, 110), 1.5));
            painter.setBrush(QColor(255, 210, 110));
            painter.drawEllipse(QPointF(bin_x, y), 3.5, 3.5);
            painter.setBrush(Qt::NoBrush);

            const QString amplitude_text = spectrum_power_db
                                               ? QStringLiteral("%1 dB").arg(display_value, 0, 'f', 1)
                                               : QString::number(magnitude, 'e', 2);
            const double bin_step =
                bins > 1 ? std::abs(result.frequencies.value(1) -
                                    result.frequencies.value(0))
                         : 0.0;
            const QString text = QStringLiteral("f=%1 Hz  A=%2")
                                     .arg(FormatFrequency(frequency, bin_step),
                                          amplitude_text);
            const QFontMetrics metrics(this->font());
            const int text_width = metrics.horizontalAdvance(text) + 14;
            const int text_height = 20;
            int text_x = static_cast<int>(bin_x) + 10;
            if (text_x + text_width > plot.right())
                text_x = static_cast<int>(bin_x) - text_width - 10;
            const QRectF label(text_x, plot.top() + 8, text_width, text_height);
            QPainterPath label_background;
            label_background.addRoundedRect(label, 4, 4);
            painter.fillPath(label_background, QColor(20, 20, 20, 210));
            painter.setPen(QPen(QColor(255, 190, 80, 180), 1));
            painter.drawPath(label_background);
            painter.setPen(kText);
            painter.drawText(label, Qt::AlignCenter, text);
        }
    }
}

void beamedge::client::SpectrumWidget::drawFrequencySelection(
    QPainter &painter, const QRect &plot, double minFrequency, double frequencySpan)
{
    if (!this->selecting_)
        return;
    const int x1 = std::clamp(this->selectionAnchorX_, plot.left(), plot.right());
    const int x2 = std::clamp(this->selectionCurrentX_, plot.left(), plot.right());
    const int left = std::min(x1, x2);
    const int right = std::max(x1, x2);
    if (right <= left)
        return;
    const QRect selection(QPoint(left, plot.top()), QPoint(right, plot.bottom()));
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(selection, QColor(210, 210, 210, 55));
    painter.setPen(QPen(QColor(220, 220, 220, 200), 1.0, Qt::DashLine));
    painter.drawRect(selection);

    const double span = std::max(1e-9, frequencySpan);
    const double frequency_left =
        minFrequency + static_cast<double>(left - plot.left()) /
                           std::max(1, plot.width()) * span;
    const double frequency_right =
        minFrequency + static_cast<double>(right - plot.left()) /
                           std::max(1, plot.width()) * span;
    const QString text = QStringLiteral("%1 – %2 Hz")
                             .arg(FormatFrequency(frequency_left, frequencySpan / 4.0),
                                  FormatFrequency(frequency_right, frequencySpan / 4.0));
    painter.setFont(this->font());
    const QFontMetrics metrics(painter.font());
    const int width = metrics.horizontalAdvance(text) + 12;
    const int text_x = std::clamp((left + right - width) / 2,
                                  plot.left() + 4, plot.right() - width - 4);
    const QRectF label(text_x, plot.top() + 6, width, 18);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(20, 20, 20, 210));
    painter.drawRoundedRect(label, 3, 3);
    painter.setPen(kText);
    painter.drawText(label, Qt::AlignCenter, text);
}
