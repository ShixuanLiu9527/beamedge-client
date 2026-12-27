#ifndef BEAMEDGE_CLIENT_ARRAY_GEOMETRY_WIDGET_H
#define BEAMEDGE_CLIENT_ARRAY_GEOMETRY_WIDGET_H

#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

namespace beamedge
{
    namespace client
    {
        /**
         * @brief 2D draggable view of microphone array element X/Y positions.
         */
        class ArrayGeometryWidget : public QWidget
        {
            Q_OBJECT

        public:
            explicit ArrayGeometryWidget(QWidget *parent = nullptr);

            void setElements(const QVector<QPointF> &positions,
                             const QStringList &channels);
            void setElementPosition(int index, double x, double y,
                                    bool recomputeRange = true);
            void setElementChannel(int index, const QString &channel);
            int elementCount() const { return this->elements_.size(); }

        signals:
            void elementPositionChanged(int index, double x, double y);

        protected:
            void paintEvent(QPaintEvent *event) override;
            void mousePressEvent(QMouseEvent *event) override;
            void mouseMoveEvent(QMouseEvent *event) override;
            void mouseReleaseEvent(QMouseEvent *event) override;
            void leaveEvent(QEvent *event) override;

        private:
            struct Element
            {
                double x = 0.0;
                double y = 0.0;
                QString channel;
            };

            void recomputeRange();
            QRectF plotRect() const;
            double elementRadius() const;
            QPointF dataToScreen(double x, double y) const;
            bool screenToData(const QPointF &screen, double *x, double *y) const;
            int hitTest(const QPointF &screen) const;
            QString elementLabel(int index) const;

            QVector<Element> elements_;
            double range_ = 0.12;
            int hoverIndex_ = -1;
            int dragIndex_ = -1;
            double dragOffsetX_ = 0.0;
            double dragOffsetY_ = 0.0;
        };
    }
}

#endif
