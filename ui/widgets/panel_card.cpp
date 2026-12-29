#include "ui/widgets/panel_card.h"

#include <QColor>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QSize>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include "ui/app_icon.h"
#include "ui/i18n.h"
#include "ui/theme.h"

beamedge::client::PanelCard::PanelCard(const QString &title, QWidget *parent)
    : QFrame(parent)
{
    this->setObjectName(QStringLiteral("panelCard"));
    this->setAttribute(Qt::WA_StyledBackground, true);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 10, 12, 12);
    outer->setSpacing(8);
    this->outerLayout_ = outer;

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

    this->collapseButton_ = new QToolButton;
    this->collapseButton_->setObjectName(QStringLiteral("panelCollapse"));
    this->collapseButton_->setCursor(Qt::PointingHandCursor);
    this->collapseButton_->setFixedSize(18, 18);
    this->collapseButton_->setIconSize(QSize(12, 12));
    this->collapseButton_->setAutoRaise(true);
    this->collapseButton_->hide();
    header->addWidget(this->collapseButton_);
    connect(this->collapseButton_, &QToolButton::clicked, this,
            [this]() { this->setCollapsed(!this->collapsed_); });
    outer->addLayout(header);

    this->body_ = new QWidget;
    this->body_->setObjectName(QStringLiteral("panelBody"));
    this->content_ = new QVBoxLayout(this->body_);
    this->content_->setContentsMargins(0, 0, 0, 0);
    this->content_->setSpacing(6);
    outer->addWidget(this->body_, 1);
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

void beamedge::client::PanelCard::setCompact(bool compact)
{
    if (this->outerLayout_ == nullptr)
        return;
    this->outerLayout_->setContentsMargins(compact ? 8 : 12, compact ? 7 : 10,
                                            compact ? 8 : 12, compact ? 8 : 12);
    this->outerLayout_->setSpacing(compact ? 5 : 8);
    if (this->content_ != nullptr)
        this->content_->setSpacing(compact ? 5 : 6);
}

void beamedge::client::PanelCard::setCollapsible(bool collapsible)
{
    this->collapsible_ = collapsible;
    if (this->collapseButton_ != nullptr)
        this->collapseButton_->setVisible(collapsible);
    if (!collapsible)
        this->setCollapsed(false);
    else
        this->updateCollapseButton();
}

void beamedge::client::PanelCard::setCollapsed(bool collapsed)
{
    if (!this->collapsible_)
        collapsed = false;
    if (this->collapsed_ == collapsed)
        return;
    this->collapsed_ = collapsed;
    if (this->body_ != nullptr)
        this->body_->setVisible(!collapsed);
    this->updateCollapseButton();
    this->updateGeometry();
}

void beamedge::client::PanelCard::updateCollapseButton()
{
    if (this->collapseButton_ == nullptr)
        return;
    const bool dark = darkTheme();
    const QColor color = dark ? QColor(QStringLiteral("#c8c8c8"))
                              : QColor(QStringLiteral("#5c5c5c"));
    const QString icon_path = this->collapsed_
                                  ? QStringLiteral(":/icons/action/chevron_down.svg")
                                  : QStringLiteral(":/icons/action/chevron_up.svg");
    this->collapseButton_->setIcon(makeSvgIcon(icon_path, color, 12));
    const QString tooltip = this->collapsed_ ? I18N("展开") : I18N("收起");
    this->collapseButton_->setToolTip(tooltip);
    this->collapseButton_->setAccessibleName(tooltip);
}
