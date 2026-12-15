#ifndef BEAMEDGE_CLIENT_INFERENCE_BAR_WIDGET_H
#define BEAMEDGE_CLIENT_INFERENCE_BAR_WIDGET_H

#include <QVector>
#include <QWidget>
#include "core/beam_frame.h"

class QMouseEvent;

namespace beamedge
{
    namespace client
    {
        /**
         * @brief Horizontal bar chart for the Q31 inference tensor.
         *
         * Bars are normalized per frame to [0, 100]%. One horizontal row is drawn
         * per tensor element and the argmax index is shown in the title.
         */
        class InferenceBarWidget : public QWidget
        {
        public:
            explicit InferenceBarWidget(QWidget *parent = nullptr);

            void setInferenceFrame(const InferenceFrame &frame);
            void setExpectedLength(int length);
            void clear();

            QSize sizeHint() const override;
            QSize minimumSizeHint() const override;

        protected:
            void paintEvent(QPaintEvent *event) override;
            void mouseMoveEvent(QMouseEvent *event) override;
            void leaveEvent(QEvent *event) override;

        private:
            QRect plotRect() const;
            int barIndexAt(int y) const;

            InferenceFrame frame_;
            QVector<double> percentages_;
            int argMax_ = -1;
            int expectedLength_ = 0;
            int hoverIndex_ = -1;
            bool hasFrame_ = false;
        };
    }
}

#endif
