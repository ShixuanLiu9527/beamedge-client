#ifndef BEAMEDGE_CLIENT_HEMISPHERE_WIDGET_H
#define BEAMEDGE_CLIENT_HEMISPHERE_WIDGET_H

#include <QColor>
#include <QImage>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QWidget>
#include "core/beam_frame.h"
#include "core/fibonacci.h"

namespace beamedge
{
    namespace client
    {
        class HemisphereWidget : public QWidget
        {
            Q_OBJECT

        public:
            enum class DisplayMode
            {
                PowerDb,
                Linear
            };

            explicit HemisphereWidget(QWidget *parent = nullptr);

            void setScanFrame(const ScanFrame &frame);
            void setDisplayMode(DisplayMode mode);
            DisplayMode displayMode() const { return this->mode_; }
            void clear();
            void setBeamDirection(double altDeg, double azDeg);
            void setColorScaleLocked(bool locked, double minDb = 0.0, double maxDb = 0.0);
            void setResolution(int resolution);
            void setThreeDEnabled(bool enabled);
            bool threeDEnabled() const { return this->threeD_; }

        signals:
            void beamDirectionPicked(double altDeg, double azDeg);

        protected:
            void paintEvent(QPaintEvent *event) override;
            void mousePressEvent(QMouseEvent *event) override;
            void mouseReleaseEvent(QMouseEvent *event) override;
            void mouseMoveEvent(QMouseEvent *event) override;
            void mouseDoubleClickEvent(QMouseEvent *event) override;
            void wheelEvent(QWheelEvent *event) override;
            void leaveEvent(QEvent *event) override;
            void resizeEvent(QResizeEvent *event) override;

        private:
            QRect circleRect() const;
            void rebuildImage();
            QVector<double> buildColorGrid() const;
            void paint3D(QPainter &painter);
            void drawColorBar(QPainter &painter);
            void drawTitle(QPainter &painter);
            QColor colorFor(double normalized) const;
            bool pointToWidget(const GridPoint &point, QPointF *target) const;
            int nearestPoint(const QPointF &position, double *distance) const;
            QRectF colorBarRect() const;
            QString hoverText() const;
            void drawOverlay(QPainter &painter) const;
            double displayValue(int index) const;
            double scaleMinValue() const;
            double scaleMaxValue() const;
            QString formatValue(double value) const;
            QString unitLabel() const;
            void updateColorScale();

            ScanFrame frame_;
            QVector<GridPoint> grid_;
            QImage image_;
            QVector<double> colorGrid_;
            bool hasFrame_ = false;
            bool mismatch_ = false;
            int resolution_ = 256;
            bool imageDirty_ = true;
            DisplayMode mode_ = DisplayMode::PowerDb;

            bool hasBeam_ = true;
            double beamAltDeg_ = 90.0;
            double beamAzDeg_ = 0.0;

            bool scaleLocked_ = false;
            double scaleMinDb_ = 0.0;
            double scaleMaxDb_ = 1.0;

            QPoint cursorPos_;
            bool cursorInside_ = false;
            int hoverIndex_ = -1;

            bool threeD_ = false;
            double viewYawDeg_ = -20.0;
            double viewPitchDeg_ = 40.0;
            double viewZoom_ = 1.0;
            QPointF viewPan_;
            bool rotating_ = false;
            bool panning_ = false;
            QPoint lastMousePos_;
        };
    }
}

#endif
