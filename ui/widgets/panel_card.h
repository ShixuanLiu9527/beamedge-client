#ifndef BEAMEDGE_CLIENT_PANEL_CARD_H
#define BEAMEDGE_CLIENT_PANEL_CARD_H

#include <QFrame>
#include <QString>

class QHBoxLayout;
class QLabel;
class QToolButton;
class QVBoxLayout;

namespace beamedge
{
    namespace client
    {
        class PanelCard : public QFrame
        {
            Q_OBJECT

        public:
            explicit PanelCard(const QString &title, QWidget *parent = nullptr);

            QVBoxLayout *contentLayout() const { return this->content_; }
            void setTitle(const QString &title);
            void setHelpText(const QString &text);
            void addHeaderWidget(QWidget *widget);

        private:
            QHBoxLayout *header_ = nullptr;
            QLabel *titleLabel_ = nullptr;
            QToolButton *helpButton_ = nullptr;
            QVBoxLayout *content_ = nullptr;
        };
    }
}

#endif
