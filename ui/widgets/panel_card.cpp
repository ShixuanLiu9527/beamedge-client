#include "ui/widgets/panel_card.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>

beamedge::client::PanelCard::PanelCard(const QString &title, QWidget *parent)
    : QFrame(parent)
{
    this->setObjectName(QStringLiteral("panelCard"));
    this->setAttribute(Qt::WA_StyledBackground, true);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 10, 12, 12);
    outer->setSpacing(8);

    auto *header = new QHBoxLayout;
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(8);
    this->header_ = header;

    auto *accent = new QFrame;
    accent->setObjectName(QStringLiteral("panelAccent"));
    accent->setFixedSize(3, 14);
    header->addWidget(accent);

    this->titleLabel_ = new QLabel(title);
    this->titleLabel_->setObjectName(QStringLiteral("panelTitle"));
    header->addWidget(this->titleLabel_, 1);

    this->helpButton_ = new QToolButton;
    this->helpButton_->setObjectName(QStringLiteral("panelHelp"));
    this->helpButton_->setText(QStringLiteral("?"));
    this->helpButton_->setCursor(Qt::PointingHandCursor);
    this->helpButton_->setFixedSize(16, 16);
    this->helpButton_->hide();
    header->addWidget(this->helpButton_);
    outer->addLayout(header);

    this->content_ = new QVBoxLayout;
    this->content_->setContentsMargins(0, 0, 0, 0);
    this->content_->setSpacing(6);
    outer->addLayout(this->content_, 1);
}

void beamedge::client::PanelCard::setTitle(const QString &title)
{
    this->titleLabel_->setText(title);
}

void beamedge::client::PanelCard::setHelpText(const QString &text)
{
    this->helpButton_->setToolTip(text);
    this->helpButton_->setVisible(!text.isEmpty());
}

void beamedge::client::PanelCard::addHeaderWidget(QWidget *widget)
{
    if (widget == nullptr || this->header_ == nullptr)
        return;
    const int index = this->header_->indexOf(this->helpButton_);
    this->header_->insertWidget(index >= 0 ? index : this->header_->count(), widget);
}
