#ifndef BEAMEDGE_CLIENT_HEMISPHERE_WIDGET_H
#define BEAMEDGE_CLIENT_HEMISPHERE_WIDGET_H

#include <QColor>
#include <QImage>
#include <QPixmap>
#include <QPoint>
#include <QPointF>
#include <QRect>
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
                Spl,
                SoundPressure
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
            void setShowRawData(bool enabled);
            bool showRawData() const { return this->showRawData_; }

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
            struct ImagePixel
            {
                quint32 offset = 0;
                int i00 = 0;
                int i01 = 0;
                int i10 = 0;
                int i11 = 0;
                float fx = 0.0f;
                float fy = 0.0f;
            };

            struct SurfacePixel
            {
                quint32 offset = 0;
                int i00 = 0;
                int i01 = 0;
                int i10 = 0;
                int i11 = 0;
                float fx = 0.0f;
                float fy = 0.0f;
                float shade = 1.0f;
                bool hasData = false;
            };

            QRect circleRect() const;
            void ensureBackgroundLayer(bool withCircle);
            void ensureStaticLayers();
            void rebuildImage();
            QVector<double> buildColorGrid();
            void rebuildInterpolationPlan();
            void buildImagePlan(int resolution, double altMinDeg);
            void buildSurfacePlan(const QRect &view,
                                  const QPointF &center,
                                  double scale,
                                  double yawDeg,
                                  double pitchDeg,
                                  int imageWidth,
                                  int imageHeight);
            void rebuild3DStaticLayers(const QRect &view,
                                       const QPointF &center,
                                       double scale,
                                       double yawDeg,
                                       double pitchDeg);
            void paint3D(QPainter &painter);
            void drawRawData(QPainter &painter, const QRect &circle) const;
            void drawColorBar(QPainter &painter);
            void drawInfoBox(QPainter &painter);
            QColor colorFor(double normalized) const;
            bool pointToWidget(const GridPoint &point, QPointF *target) const;
            QRectF colorBarRect() const;
            double sampleColorGrid(double altDeg, double azDeg) const;
            double hoverDisplayValue() const;
            QString hoverText() const;
            void drawOverlay(QPainter &painter) const;
            double scaleMinValue() const;
            double scaleMaxValue() const;
            QString formatValue(double value) const;
            QString unitLabel() const;
            void updateColorScale();

            ScanFrame frame_;
            QVector<GridPoint> grid_;
            QImage image_;
            QPixmap backgroundLayer_;
            int backgroundWidth_ = 0;
            int backgroundHeight_ = 0;
            double backgroundDpr_ = 0.0;
            bool backgroundWithCircle_ = false;
            QPixmap overlayLayer_;
            int layerWidth_ = 0;
            int layerHeight_ = 0;
            double layerDpr_ = 0.0;
            double layerAltMin_ = -1.0;
            QVector<double> colorGrid_;
            QVector<int> interpIndices_;
            QVector<float> interpWeights_;
            int interpNeighborCount_ = 0;
            bool interpolationDirty_ = true;
            double peakAltDeg_ = 0.0;
            double peakAzDeg_ = 0.0;
            bool hasPeak_ = false;
            QVector<ImagePixel> imagePixels_;
            int imagePlanResolution_ = 0;
            double imagePlanAltMinDeg_ = 0.0;
            bool imagePlanValid_ = false;
            QImage surfaceImage_;
            QPixmap sceneDecorLayer_;
            QVector<SurfacePixel> surfacePixels_;
            int surfacePlanWidth_ = 0;
            int surfacePlanHeight_ = 0;
            QRect surfacePlanView_;
            QPointF surfacePlanCenter_;
            double surfacePlanScale_ = 0.0;
            double surfacePlanYawDeg_ = 0.0;
            double surfacePlanPitchDeg_ = 0.0;
            double surfacePlanZoom_ = 0.0;
            QPointF surfacePlanPan_;
            double surfacePlanAltMinDeg_ = 0.0;
            bool surfacePlanValid_ = false;
            bool hasFrame_ = false;
            bool mismatch_ = false;
            int resolution_ = 256;
            bool imageDirty_ = true;
            DisplayMode mode_ = DisplayMode::Spl;

            bool hasBeam_ = true;
            double beamAltDeg_ = 90.0;
            double beamAzDeg_ = 0.0;

            bool scaleLocked_ = false;
            double scaleMinDb_ = 0.0;
            double scaleMaxDb_ = 1.0;

            QPoint cursorPos_;
            bool cursorInside_ = false;
            bool hoverValid_ = false;
            double hoverAltDeg_ = 0.0;
            double hoverAzDeg_ = 0.0;

            bool threeD_ = false;
            bool showRawData_ = false;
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
