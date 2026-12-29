#ifndef BEAMEDGE_CLIENT_PANEL_CARD_H
#define BEAMEDGE_CLIENT_PANEL_CARD_H

#include <QFrame>
#include <QString>

class QHBoxLayout;
class QLabel;
class QToolButton;
class QVBoxLayout;
class QWidget;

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
            void setCompact(bool compact);
            void setCollapsible(bool collapsible);
            bool isCollapsible() const { return this->collapsible_; }
            void setCollapsed(bool collapsed);
            bool isCollapsed() const { return this->collapsed_; }

        private:
            void updateCollapseButton();

            QVBoxLayout *outerLayout_ = nullptr;
            QHBoxLayout *header_ = nullptr;
            QLabel *titleLabel_ = nullptr;
            QToolButton *helpButton_ = nullptr;
            QToolButton *collapseButton_ = nullptr;
            QWidget *body_ = nullptr;
            QVBoxLayout *content_ = nullptr;
            bool collapsible_ = false;
            bool collapsed_ = false;
        };
    }
}

#endif
