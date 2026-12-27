#ifndef BEAMEDGE_CLIENT_TOGGLE_SWITCH_H
#define BEAMEDGE_CLIENT_TOGGLE_SWITCH_H

#include <QAbstractButton>
#include <QPropertyAnimation>
#include <QRectF>

namespace beamedge
{
    namespace client
    {
        /** @brief Compact sliding on/off switch. */
        class ToggleSwitch : public QAbstractButton
        {
            Q_OBJECT
            Q_PROPERTY(qreal position READ position WRITE setPosition)

        public:
            explicit ToggleSwitch(QWidget *parent = nullptr);

            QSize sizeHint() const override;

            qreal position() const { return this->position_; }
            void setPosition(qreal position);
            void setCheckedImmediately(bool checked);

        protected:
            void paintEvent(QPaintEvent *event) override;

        private:
            QRectF trackRect() const;

            qreal position_ = 0.0;
            QPropertyAnimation *animation_ = nullptr;
        };
    }
}

#endif
