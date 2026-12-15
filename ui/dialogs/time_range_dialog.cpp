#include "ui/dialogs/time_range_dialog.h"

#include <algorithm>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QVBoxLayout>
#include "ui/i18n.h"

beamedge::client::TimeRangeDialog::TimeRangeDialog(double durationSeconds,
                                                double startSeconds,
                                                double endSeconds,
                                                QWidget *parent)
    : QDialog(parent), durationSeconds_(std::max(0.0, durationSeconds))
{
    this->setWindowTitle(I18N("选择回放时间段"));
    this->setMinimumWidth(460);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);
    auto *duration_label = new QLabel(
        I18N("录制总时长: %1 s").arg(this->durationSeconds_, 0, 'f', 3));
    layout->addWidget(duration_label);

    auto *form = new QFormLayout;
    this->startSpin_ = new QDoubleSpinBox;
    this->startSpin_->setRange(0.0, this->durationSeconds_);
    this->startSpin_->setDecimals(1);
    this->startSpin_->setSingleStep(0.1);
    this->startSpin_->setSuffix(QStringLiteral(" s"));
    this->startSpin_->setValue(std::clamp(startSeconds, 0.0, this->durationSeconds_));
    this->startSpin_->setToolTip(I18N("回放时间段起点(秒),必须小于结束时刻."));

    this->endSpin_ = new QDoubleSpinBox;
    this->endSpin_->setRange(0.0, this->durationSeconds_);
    this->endSpin_->setDecimals(1);
    this->endSpin_->setSingleStep(0.1);
    this->endSpin_->setSuffix(QStringLiteral(" s"));
    this->endSpin_->setValue(std::clamp(endSeconds, 0.0, this->durationSeconds_));
    this->endSpin_->setToolTip(I18N("回放时间段终点(秒),不能超过录制总时长."));
    this->endSpin_->setMinimum(this->startSpin_->value());
    if (this->endSpin_->value() < this->startSpin_->value())
        this->endSpin_->setValue(this->startSpin_->value());

    form->addRow(I18N("开始时刻"), this->startSpin_);
    form->addRow(I18N("结束时刻"), this->endSpin_);
    layout->addLayout(form);

    auto *hint = new QLabel(I18N(
        "也可以直接在波形上按住鼠标左键拖动选择时间段;回放时按住右键可平移视图."));
    hint->setWordWrap(true);
    hint->setProperty("role", "hint");
    layout->addWidget(hint);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    connect(this->startSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double value)
            {
                this->endSpin_->setMinimum(value);
                if (this->endSpin_->value() < value)
                    this->endSpin_->setValue(value);
            });
    connect(buttons, &QDialogButtonBox::accepted, this, &TimeRangeDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &TimeRangeDialog::reject);
}

double beamedge::client::TimeRangeDialog::startSeconds() const
{
    return this->startSpin_->value();
}

double beamedge::client::TimeRangeDialog::endSeconds() const
{
    return this->endSpin_->value();
}

void beamedge::client::TimeRangeDialog::accept()
{
    if (this->endSpin_->value() <= this->startSpin_->value())
    {
        QMessageBox::warning(this, I18N("选择回放时间段"),
                             I18N("结束时刻必须大于开始时刻"));
        return;
    }
    QDialog::accept();
}
