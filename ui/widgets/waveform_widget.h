#ifndef BEAMEDGE_CLIENT_WAVEFORM_WIDGET_H
#define BEAMEDGE_CLIENT_WAVEFORM_WIDGET_H

#include <QtGlobal>
#include <QElapsedTimer>
#include <QPoint>
#include <QWidget>
#include "core/waveform_buffer.h"

namespace beamedge
{
    namespace client
    {
        class WaveformWidget : public QWidget
        {
            Q_OBJECT

        public:
            enum class YMode
            {
                Adaptive,
                FixedRange,
                ZeroCenterFixed,
                ZeroCenterAdaptive
            };

            explicit WaveformWidget(QWidget *parent = nullptr);

            void setBuffer(WaveformBuffer *buffer);
            void setDefaultWindowSeconds(double seconds);
            void setViewWindowSeconds(double seconds);
            void setAutoFollow(bool enabled);
            bool autoFollow() const { return this->autoFollow_; }
            void setFrozen(bool frozen);
            bool frozen() const { return this->frozen_; }
            void resetView();

            void setViewRange(qint64 startSample, qint64 spanSamples);
            qint64 viewStartSamples() const { return this->viewStart_; }
            qint64 viewSpanSamples() const;
            void setPlayheadSample(qint64 sample, bool visible);
            void setSelectionEnabled(bool enabled);
            bool selectionEnabled() const { return this->selectionEnabled_; }
            void zoomTime(double factor);
            void panTime(double fractionOfSpan);

            void setYMode(YMode mode);
            YMode yMode() const { return this->yMode_; }
            void setYFixedRange(double minimum, double maximum);
            void setYZeroRange(double amplitude);
            void setMeasureCursorsVisible(bool visible);

        signals:
            void autoFollowChanged(bool enabled);
            void yViewChanged(int mode, double minimum, double maximum);
            void selectionStarted();
            void rangeSelected(qint64 startSample, qint64 endSample);
            void resetViewRequested();

        protected:
            void paintEvent(QPaintEvent *event) override;
            void wheelEvent(QWheelEvent *event) override;
            void mousePressEvent(QMouseEvent *event) override;
            void mouseMoveEvent(QMouseEvent *event) override;
            void mouseReleaseEvent(QMouseEvent *event) override;
            void mouseDoubleClickEvent(QMouseEvent *event) override;
            void leaveEvent(QEvent *event) override;

        private:
            QRect plotRect() const;
            qint64 currentSpanSamples() const;
            void ensureView();
            void setAutoFollowInternal(bool enabled);
            void zoomX(double factor, int anchorX);
            void zoomY(double factor, int anchorY);
            qint64 xToSample(int x) const;
            int sampleToX(qint64 sample) const;
            void drawNoData(QPainter &painter);
            void yRangeForView(qint64 first, qint64 last, float *minimum, float *maximum) const;
            void drawPlayhead(QPainter &painter);
            void drawSelection(QPainter &painter);
            void drawMeasureCursors(QPainter &painter);
            void drawOverlay(QPainter &painter);
            int measureCursorAt(const QPoint &position) const;
            struct IntervalStats
            {
                bool valid = false;
                double rms = 0.0;
                double peakToPeak = 0.0;
            };
            IntervalStats measureIntervalStats() const;
            mutable IntervalStats cachedStats_;
            mutable double cachedStatsA_ = -1.0;
            mutable double cachedStatsB_ = -1.0;
            mutable QElapsedTimer statsClock_;

            WaveformBuffer *buffer_ = nullptr;
            bool autoFollow_ = true;
            bool frozen_ = false;
            bool dragging_ = false;
            bool cursorVisible_ = false;
            QPoint lastMousePos_;
            QPoint cursorPos_;
            qint64 viewStart_ = 0;
            qint64 viewSpan_ = 0;
            YMode yMode_ = YMode::ZeroCenterAdaptive;
            double yFixedMin_ = -1.0;
            double yFixedMax_ = 1.0;
            double yZeroRange_ = 1.0;
            double defaultWindowSeconds_ = 10.0;
            double viewSampleRate_ = 0.0;
            qint64 playheadSample_ = 0;
            bool playheadVisible_ = false;
            bool selectionEnabled_ = false;
            bool selecting_ = false;
            qint64 selectionAnchorSample_ = 0;
            qint64 selectionCurrentSample_ = 0;
            int selectionAnchorX_ = 0;
            double measureA_ = 1.0 / 3.0;
            double measureB_ = 2.0 / 3.0;
            int measureDrag_ = 0;
            int measureHover_ = 0;
            bool measureCursorsVisible_ = false;
        };
    }
}

#endif
