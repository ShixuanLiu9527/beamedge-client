#ifndef BEAMEDGE_CLIENT_SPECTRUM_WIDGET_H
#define BEAMEDGE_CLIENT_SPECTRUM_WIDGET_H

#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>
#include <QPixmap>
#include <QVector>
#include <QWidget>

class QImage;
class QPainter;
class QTimer;

namespace beamedge
{
    namespace client
    {
        enum class SpectrumWindow
        {
            Rectangular,
            Hann,
            Hamming,
            Blackman
        };

        enum class SpectrumDisplayMode
        {
            Spectrum,
            Stft
        };

        /**
         * @brief Frequency spectrum of the currently displayed waveform window.
         *
         * The FFT runs on a worker thread. The caller snapshots the current
         * display window and hands it to setInput(); the widget paints the
         * latest result without blocking the UI thread.
         */
        class SpectrumWidget : public QWidget
        {
            Q_OBJECT

        public:
            /** Upper bound for samples used by one FFT update. */
            static constexpr int kMaxInputSamples = 2097152;
            /** Upper bound for the STFT window; the UI keeps interval/overlap within it. */
            static constexpr int kMaxStftFrameSize = 16384;

            explicit SpectrumWidget(QWidget *parent = nullptr);
            ~SpectrumWidget() override;

            void setInput(const QVector<float> &samples, double sampleRateHz);
            void setStatusMessage(const QString &message);
            void clear();

            void setWindow(SpectrumWindow window);
            void setRemoveDc(bool enabled);
            void setResampleRate(double targetRateHz);
            void setDisplayMode(SpectrumDisplayMode mode);
            void setStftIntervalSeconds(double seconds);
            void setTimeOffsetSeconds(double seconds);
            void setFrequencyRange(double minHz, double maxHz);
            void setSpectrumPowerMode(bool powerDb);
            void setStftPowerMode(bool powerDb);
            void setStftOverlap(double overlapFraction);
            void setStftInfoText(const QString &text);
            void setSpectrumMeasureCursorsVisible(bool visible);
            void setStftMeasureCursorsVisible(bool visible);
            void setRangeSelectionEnabled(bool enabled);
            bool rangeSelectionEnabled() const { return this->rangeSelectionEnabled_; }
            void resetFrequencyZoom();
            void zoomOutFrequency();
            bool frequencyZoomActive() const { return this->frequencyZoomActive_; }

        signals:
            void selectionStarted();
            void frequencyRangeSelected(double minHz, double maxHz);
            void frequencyZoomChanged();

        public:
            struct ExportData
            {
                QVector<double> frequencies;
                QVector<double> magnitudes;
                double sampleRateHz = 0.0;
                int sourceSamples = 0;
                int fftSize = 0;
            };

            struct StftExportData
            {
                QVector<double> times;
                QVector<double> frequencies;
                QVector<float> magnitudes;
                double sampleRateHz = 0.0;
                double overlap = -1.0;
                int fftSize = 0;
                int frames = 0;
                int bins = 0;
            };

            bool hasData() const;
            bool spectrumExportData(ExportData *data) const;
            bool stftExportData(StftExportData *data) const;
            QImage renderImage(const QSize &logicalSize, qreal scale);

            QSize sizeHint() const override;
            QSize minimumSizeHint() const override;

        protected:
            void paintEvent(QPaintEvent *event) override;
            void mousePressEvent(QMouseEvent *event) override;
            void mouseMoveEvent(QMouseEvent *event) override;
            void mouseReleaseEvent(QMouseEvent *event) override;
            void mouseDoubleClickEvent(QMouseEvent *event) override;
            void leaveEvent(QEvent *event) override;

        private:
            struct Settings
            {
                SpectrumWindow window = SpectrumWindow::Hann;
                bool removeDc = false;
                double resampleRateHz = 0.0;
                SpectrumDisplayMode displayMode = SpectrumDisplayMode::Spectrum;
                double stftIntervalSeconds = 0.02;
                double stftOverlap = 0.5;
                double timeOffsetSeconds = 0.0;
                bool spectrumPowerDb = false;
                bool stftPowerDb = true;
                double frequencyMinHz = 0.0;
                double frequencyLimitHz = 0.0;
            };

            struct Result
            {
                QVector<double> frequencies;
                QVector<double> magnitudes;
                double sampleRateHz = 0.0;
                double displayMinHz = 0.0;
                double displayMaxHz = 0.0;
                int sourceSamples = 0;
                int fftSize = 0;
                bool stft = false;
                QVector<double> stftTimes;
                QVector<double> stftFrequencies;
                QVector<float> stftMagnitudes;
                int stftFrames = 0;
                int stftBins = 0;
                double stftMaxMagnitude = 0.0;
                double stftStartSeconds = 0.0;
                double stftDurationSeconds = 0.0;
            };

            void workerLoop();
            bool computeCancelled(quint64 generation) const;
            Result compute(const QVector<float> &samples, double sampleRateHz,
                           const Settings &settings, quint64 generation);
            Result computeSpectrum(const std::vector<double> &samples, double sampleRateHz,
                                   const Settings &settings);
            Result computeStft(const std::vector<double> &samples, double sampleRateHz,
                               const Settings &settings, quint64 generation);
            void destroyPlan();
            QRect plotRect() const;
            QRect plotRectForSize(const QSize &size) const;
            QRect stftHeatRect() const;
            bool stftMode() const;
            int stftMeasureCursorAt(const QPoint &position) const;
            void drawStftMeasureCursors(QPainter &painter, const QRect &heat);
            void drawStftHover(QPainter &painter, const QRect &heat, const Result &result,
                               bool powerDb);
            int spectrumMeasureCursorAt(const QPoint &position) const;
            bool effectiveFrequencyRange(const Result &result, double *minHz,
                                         double *maxHz) const;
            static int nearestBin(const Result &result, double frequencyHz);
            int visibleBinAtX(const QRect &plot, const Result &result, double minHz,
                              double maxHz, int x) const;
            double frequencyToX(const QRect &plot, double minHz, double frequencySpan,
                                double frequencyHz) const;
            void drawSpectrumMeasureCursors(QPainter &painter, const QRect &plot,
                                            const Result &result, bool powerDb,
                                            double minFrequency, double frequencySpan);
            void drawFrequencySelection(QPainter &painter, const QRect &plot,
                                        double minFrequency, double frequencySpan);
            void repaintSpectrumCursor(int oldX, int newX);
            void repaintSpectrumMeasureCursors(int oldAX, int newAX,
                                               int oldBX, int newBX);
            void paintScene(QPainter &painter, const QSize &size, bool drawCursor);

            std::thread worker_;
            mutable std::mutex mutex_;
            std::condition_variable condition_;
            bool stop_ = false;
            bool pending_ = false;
            QVector<float> pendingSamples_;
            double pendingRate_ = 0.0;
            Settings settings_;
            quint64 pendingGeneration_ = 0;
            quint64 resultGeneration_ = 0;
            quint64 refreshedGeneration_ = 0;
            QPixmap spectrumCurveCache_;
            QSize spectrumCurveSize_;
            quint64 spectrumCurveGeneration_ = 0;
            bool spectrumCurvePower_ = false;
            double spectrumCurveMinHz_ = 0.0;
            double spectrumCurveMaxHz_ = 0.0;
            std::shared_ptr<Result> result_ = std::make_shared<Result>();
            QTimer *refreshTimer_ = nullptr;
            bool hasData_ = false;
            QString statusMessage_;
            QString stftInfoText_;
            bool cursorVisible_ = false;
            bool cursorDragging_ = false;
            int cursorX_ = -1;
            bool rangeSelectionEnabled_ = false;
            bool selecting_ = false;
            int selectionAnchorX_ = 0;
            int selectionCurrentX_ = 0;
            bool frequencyZoomActive_ = false;
            double frequencyZoomMinHz_ = 0.0;
            double frequencyZoomMaxHz_ = 0.0;
            std::vector<std::pair<double, double>> frequencyZoomHistory_;
            bool spectrumMeasureCursorsVisible_ = false;
            double spectrumCursorA_ = 0.2;
            double spectrumCursorB_ = 0.8;
            int spectrumMeasureDrag_ = 0;
            int spectrumMeasureHover_ = 0;
            double stftCursorA_ = 1.0 / 3.0;
            double stftCursorB_ = 2.0 / 3.0;
            int stftMeasureDrag_ = 0;
            int stftMeasureHover_ = 0;
            bool stftMeasureCursorsVisible_ = false;
            bool stftHoverVisible_ = false;
            QPoint stftHoverPos_;
            void *plan_ = nullptr;
            double *planInput_ = nullptr;
            void *planOutput_ = nullptr;
            int planSize_ = 0;
        };
    }
}

#endif
