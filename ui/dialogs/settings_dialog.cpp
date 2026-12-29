#include "ui/dialogs/settings_dialog.h"

#include <algorithm>
#include <cmath>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include "ui/app_icon.h"
#include "ui/theme.h"
#include "ui/widgets/panel_card.h"
#include "ui/widgets/toggle_switch.h"
#include "ui/i18n.h"

namespace
{
    QFormLayout *MakeFormLayout()
    {
        auto *form = new QFormLayout;
        form->setContentsMargins(0, 0, 0, 0);
        form->setHorizontalSpacing(10);
        form->setVerticalSpacing(8);
        return form;
    }

    QLabel *MakeHint(const QString &text)
    {
        auto *label = new QLabel(text);
        label->setWordWrap(true);
        label->setProperty("role", "hint");
        return label;
    }

    QSpinBox *MakeSpin(int minimum, int maximum, int value, const QString &suffix = QString())
    {
        auto *spin = new QSpinBox;
        spin->setRange(minimum, maximum);
        spin->setValue(value);
        if (!suffix.isEmpty())
            spin->setSuffix(suffix);
        return spin;
    }

    QDoubleSpinBox *MakeDoubleSpin(double minimum, double maximum, double value,
                                   const QString &suffix = QString())
    {
        auto *spin = new QDoubleSpinBox;
        spin->setRange(minimum, maximum);
        spin->setDecimals(1);
        spin->setValue(value);
        spin->setSingleStep(0.1);
        if (!suffix.isEmpty())
            spin->setSuffix(suffix);
        return spin;
    }

    void SetFieldToolTip(QFormLayout *form, QWidget *field, const QString &text)
    {
        field->setToolTip(text);
        if (QWidget *label = form->labelForField(field))
            label->setToolTip(text);
    }

    QScrollArea *WrapSettingsPage(QWidget *page)
    {
        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setWidget(page);
        return scroll;
    }

    bool ShowStandbyConfirmation(QWidget *parent,
                                 const QString &title,
                                 const QString &message,
                                 const QString &confirmText)
    {
        QDialog dialog(parent);
        dialog.setWindowTitle(title);
        dialog.setModal(true);
        dialog.setMinimumWidth(460);
        auto *layout = new QVBoxLayout(&dialog);
        layout->setContentsMargins(16, 16, 16, 14);
        layout->setSpacing(14);
        auto *content = new QHBoxLayout;
        content->setContentsMargins(0, 0, 0, 0);
        content->setSpacing(14);
        auto *icon_label = new QLabel;
        QStyle *style = parent != nullptr ? parent->style() : QApplication::style();
        if (style != nullptr)
        {
            icon_label->setPixmap(
                style->standardIcon(QStyle::SP_MessageBoxQuestion).pixmap(32, 32));
        }
        icon_label->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
        auto *message_label = new QLabel(message);
        message_label->setWordWrap(true);
        message_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        message_label->setMinimumWidth(380);
        content->addWidget(icon_label, 0, Qt::AlignTop);
        content->addWidget(message_label, 1);
        layout->addLayout(content);

        auto *buttons = new QDialogButtonBox;
        QPushButton *cancel_button =
            buttons->addButton(I18N("取消"), QDialogButtonBox::RejectRole);
        QPushButton *confirm_button =
            buttons->addButton(confirmText, QDialogButtonBox::AcceptRole);
        confirm_button->setProperty("accent", true);
        cancel_button->setDefault(true);
        confirm_button->setAutoDefault(false);
        layout->addWidget(buttons);
        QObject::connect(cancel_button, &QPushButton::clicked, &dialog, &QDialog::reject);
        QObject::connect(confirm_button, &QPushButton::clicked, &dialog, &QDialog::accept);
        return dialog.exec() == QDialog::Accepted;
    }

    QString StandbyStateDisplayName(const QString &state)
    {
        if (state == QStringLiteral("running"))
            return I18N("运行中");
        if (state == QStringLiteral("standby"))
            return I18N("待机中");
        if (state == QStringLiteral("entering_standby"))
            return I18N("正在进入待机...");
        if (state == QStringLiteral("exiting_standby"))
            return I18N("正在退出待机...");
        if (state == QStringLiteral("restarting_fpga"))
            return I18N("正在重启 FPGA...");
        if (state == QStringLiteral("error"))
            return I18N("错误");
        return state.isEmpty() ? I18N("未知") : state;
    }

    bool StandbyTransitioning(const QString &state)
    {
        return state == QStringLiteral("entering_standby") ||
               state == QStringLiteral("exiting_standby") ||
               state == QStringLiteral("restarting_fpga");
    }

    QString StandbyStatusField(const QJsonObject &params, const char *key)
    {
        const QJsonValue value = params.value(QLatin1String(key));
        if (value.isString())
            return value.toString();
        if (value.isDouble())
            return QString::number(value.toDouble(), 'g', 12);
        if (value.isBool())
            return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
        return QString();
    }

    double StandbyNumericField(const QJsonObject &params, const char *key, double fallback)
    {
        const QString text = StandbyStatusField(params, key).trimmed();
        bool ok = false;
        const double value = text.toDouble(&ok);
        return ok && std::isfinite(value) ? value : fallback;
    }

    bool SameAlgorithmValue(double a, double b)
    {
        return std::abs(a - b) <=
               1e-6 * std::max(1.0, std::max(std::abs(a), std::abs(b)));
    }

    bool SameAlgorithmValues(const beamedge::client::AlgorithmValues &a,
                             const beamedge::client::AlgorithmValues &b)
    {
        return SameAlgorithmValue(a.samplingFrequency, b.samplingFrequency) &&
               SameAlgorithmValue(a.waveVelocity, b.waveVelocity) &&
               SameAlgorithmValue(a.lowerFrequency, b.lowerFrequency) &&
               SameAlgorithmValue(a.upperFrequency, b.upperFrequency) &&
               SameAlgorithmValue(a.snapshotWindow, b.snapshotWindow) &&
               SameAlgorithmValue(a.covarianceAverage, b.covarianceAverage);
    }
}

beamedge::client::SettingsDialog::SettingsDialog(const AppConfig &config,
                                              const AlgorithmValues &algorithm,
                                              const ServerLimits &limits,
                                              QWidget *parent)
    : QDialog(parent), config_(config), algorithmValues_(algorithm), serverLimits_(limits)
{
    this->setWindowTitle(I18N("设置"));
    this->setWindowIcon(beamedge::client::makeSvgIcon(
        QStringLiteral(":/icons/action/gear.svg"), QColor(85, 85, 85), 24));
    this->setObjectName(QStringLiteral("settingsDialog"));
    this->setMinimumWidth(520);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);
    this->tabs_ = new QTabWidget;
    auto *tabs = this->tabs_;

    auto *client_page = new QWidget;
    client_page->setObjectName(QStringLiteral("settingsPage"));
    auto *client_layout = new QVBoxLayout(client_page);
    client_layout->setContentsMargins(10, 10, 10, 10);
    client_layout->setSpacing(8);

    auto *server_panel = new PanelCard(I18N("服务器"));
    auto *server_form = MakeFormLayout();
    server_panel->contentLayout()->addLayout(server_form);
    this->hostEdit_ = new QLineEdit(this->config_.host);
    this->portSpin_ = MakeSpin(1, 65535, this->config_.port);
    this->updatePortSpin_ = MakeSpin(1, 65535, this->config_.updatePort);
    this->connectTimeoutSpin_ = MakeSpin(500, 30000, this->config_.connectTimeoutMs, QStringLiteral(" ms"));
    this->connectTimeoutSpin_->setSingleStep(500);
    this->commandTimeoutSpin_ = MakeSpin(500, 30000, this->config_.commandTimeoutMs, QStringLiteral(" ms"));
    this->commandTimeoutSpin_->setSingleStep(500);
    this->autoReconnectCheck_ = new ToggleSwitch;
    this->autoReconnectCheck_->setCheckedImmediately(this->config_.autoReconnect);
    connect(this->autoReconnectCheck_, &QAbstractButton::toggled, this, &SettingsDialog::markDirty);
    server_form->addRow(I18N("板卡地址"), this->hostEdit_);
    server_form->addRow(I18N("板卡端口"), this->portSpin_);
    server_form->addRow(I18N("升级端口"), this->updatePortSpin_);
    server_form->addRow(I18N("连接超时"), this->connectTimeoutSpin_);
    server_form->addRow(I18N("命令超时"), this->commandTimeoutSpin_);
    server_form->addRow(I18N("断线自动重连"), this->autoReconnectCheck_);
    SetFieldToolTip(server_form, this->hostEdit_,
                    I18N("连接板卡按钮使用的板卡 IP 或主机名. 保存到 client_config.json."));
    SetFieldToolTip(server_form, this->portSpin_,
                    I18N("连接板卡按钮使用的板卡 TCP 端口. 保存到 client_config.json."));
    SetFieldToolTip(server_form, this->updatePortSpin_,
                    I18N("独立升级服务端口, 默认 8081. 需与板端 configs/server_config.json 的 update-port 一致."));
    SetFieldToolTip(server_form, this->connectTimeoutSpin_,
                    I18N("TCP 连接超时时间, 下次连接时生效."));
    SetFieldToolTip(server_form, this->commandTimeoutSpin_,
                    I18N("单条控制命令等待响应的超时时间, 下次启动后生效."));
    SetFieldToolTip(server_form, this->autoReconnectCheck_,
                    I18N("心跳超时或网络意外断开后自动重连; 手动点击断开不重连."));
    client_layout->addWidget(server_panel);

    auto *waveform_panel = new PanelCard(I18N("波形"));
    auto *waveform_form = MakeFormLayout();
    waveform_panel->contentLayout()->addLayout(waveform_form);
    this->historySpin_ = MakeSpin(5, 300, this->config_.historySeconds, QStringLiteral(" s"));
    this->defaultWindowSpin_ = MakeSpin(1, 120, this->config_.defaultWindowSeconds, QStringLiteral(" s"));
    this->beamQueueSpin_ = MakeSpin(32, 4096, this->config_.beamQueueFrames);
    waveform_form->addRow(I18N("历史长度"), this->historySpin_);
    waveform_form->addRow(I18N("默认窗口"), this->defaultWindowSpin_);
    waveform_form->addRow(I18N("接收队列帧数"), this->beamQueueSpin_);
    SetFieldToolTip(waveform_form, this->historySpin_,
                    I18N("实时波形环形缓存保留的历史时长, 单位秒. 修改后会重建缓存."));
    SetFieldToolTip(waveform_form, this->defaultWindowSpin_,
                    I18N("波形默认显示时间窗长度, 不能超过历史长度."));
    SetFieldToolTip(waveform_form, this->beamQueueSpin_,
                    I18N("网络接收与 UI 之间的 BF 帧队列容量, 下次启动后生效."));
    auto *waveform_note = MakeHint(I18N("接收队列帧数在下次启动后生效."));
    waveform_form->addRow(waveform_note);
    client_layout->addWidget(waveform_panel);

    auto *recording_panel = new PanelCard(I18N("录制"));
    auto *recording_form = MakeFormLayout();
    recording_panel->contentLayout()->addLayout(recording_form);
    auto *directory_layout = new QHBoxLayout;
    this->recordingDirectoryEdit_ = new QLineEdit(this->config_.recordingDirectory);
    auto *browse_button = new QPushButton(I18N("选择目录..."));
    directory_layout->addWidget(this->recordingDirectoryEdit_, 1);
    directory_layout->addWidget(browse_button);
    this->recordingBitDepthCombo_ = new QComboBox;
    this->recordingBitDepthCombo_->addItem(I18N("16 bit (默认)"), 16);
    this->recordingBitDepthCombo_->addItem(QStringLiteral("32 bit"), 32);
    const int bit_depth_index =
        this->recordingBitDepthCombo_->findData(this->config_.recordingBitDepth);
    this->recordingBitDepthCombo_->setCurrentIndex(bit_depth_index >= 0 ? bit_depth_index : 0);
    this->recordingDirectoryEdit_->setToolTip(
        I18N("录制文件保存目录. 每次录制会在此新建 task<任务ID>_id<序号>.ebf."));
    recording_form->addRow(I18N("录制目录"), directory_layout);
    recording_form->addRow(I18N("录制位深"), this->recordingBitDepthCombo_);
    SetFieldToolTip(recording_form, this->recordingBitDepthCombo_,
                    I18N("16 bit 对每帧做对称量化, 文件更小并记录 min/max/scale; "
                                   "32 bit 保存完整 Q16.16 原始值. 下一次录制开始时生效."));
    auto *recording_note = MakeHint(
        I18N("录制位深在下一次录制开始时生效; 录制帧不丢弃."));
    recording_form->addRow(recording_note);
    client_layout->addWidget(recording_panel);

    auto *general_note = MakeHint(
        I18N("命令超时在下次启动后生效. 其他设置在保存后立即应用."));
    client_layout->addWidget(general_note);
    client_layout->addStretch(1);
    tabs->addTab(WrapSettingsPage(client_page), I18N("客户端"));

    auto *algorithm_page = new QWidget;
    algorithm_page->setObjectName(QStringLiteral("settingsPage"));
    this->algorithmPage_ = algorithm_page;
    auto *algorithm_layout = new QVBoxLayout(algorithm_page);
    algorithm_layout->setContentsMargins(10, 10, 10, 10);
    algorithm_layout->setSpacing(8);

    auto *algorithm_panel = new PanelCard(I18N("算法参数"));
    auto *algorithm_form = MakeFormLayout();
    algorithm_panel->contentLayout()->addLayout(algorithm_form);
    const double fs_min = std::min(std::max(0.001, this->serverLimits_.minSamplingFrequencyHz),
                                   this->algorithmValues_.samplingFrequency);
    const double fs_max = std::max(std::max(fs_min, this->serverLimits_.maxSamplingFrequencyHz),
                                   this->algorithmValues_.samplingFrequency);
    const double frequency_max = std::max(this->serverLimits_.maxFrequencyHz,
                                          std::max(this->algorithmValues_.upperFrequency, fs_max / 2.0));
    const double velocity_max = std::max(this->serverLimits_.maxWaveVelocity,
                                         this->algorithmValues_.waveVelocity);
    this->samplingFrequencySpin_ = MakeDoubleSpin(
        fs_min, fs_max, this->algorithmValues_.samplingFrequency, QStringLiteral(" Hz"));
    this->waveVelocitySpin_ = MakeDoubleSpin(
        1.0, std::max(1.0, velocity_max), this->algorithmValues_.waveVelocity,
        QStringLiteral(" m/s"));
    this->lowerFrequencySpin_ = MakeDoubleSpin(
        0.1, std::max(0.1, frequency_max), this->algorithmValues_.lowerFrequency,
        QStringLiteral(" Hz"));
    this->upperFrequencySpin_ = MakeDoubleSpin(
        0.1, std::max(0.1, frequency_max), this->algorithmValues_.upperFrequency,
        QStringLiteral(" Hz"));
    this->snapshotWindowSpin_ = MakeDoubleSpin(
        1.0, 1000000.0, this->algorithmValues_.snapshotWindow);
    this->covarianceIndexSpin_ = MakeDoubleSpin(
        0.0, 0.9, this->algorithmValues_.covarianceAverage);
    algorithm_form->addRow(I18N("采样率 fs"), this->samplingFrequencySpin_);
    this->hardwareFsLabel_ = new QLabel(I18N("实际硬件分频: -"));
    this->hardwareFsLabel_->setProperty("role", "hint");
    this->hardwareFsLabel_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    this->hardwareFsLabel_->setToolTip(I18N("等待服务端返回 hardware_fs 实际采样率."));
    algorithm_form->addRow(QString(), this->hardwareFsLabel_);
    algorithm_form->addRow(I18N("声速"), this->waveVelocitySpin_);
    algorithm_form->addRow(I18N("通带下限"), this->lowerFrequencySpin_);
    algorithm_form->addRow(I18N("通带上限"), this->upperFrequencySpin_);
    algorithm_form->addRow(I18N("快照窗口"), this->snapshotWindowSpin_);
    algorithm_form->addRow(I18N("协方差平均"), this->covarianceIndexSpin_);
    SetFieldToolTip(algorithm_form, this->samplingFrequencySpin_,
                    I18N("波束形成器采样率, 单位 Hz. 范围由服务端能力决定; "
                                   "通带上限必须低于 fs/2."));
    SetFieldToolTip(algorithm_form, this->waveVelocitySpin_,
                    I18N("介质声速, 单位 m/s. 用于波束形成和空间扫描."));
    SetFieldToolTip(algorithm_form, this->lowerFrequencySpin_,
                    I18N("带通滤波下限, 单位 Hz. 要求 0 < 下限 < 上限 < fs/2."));
    SetFieldToolTip(algorithm_form, this->upperFrequencySpin_,
                    I18N("带通滤波上限, 单位 Hz. 要求 0 < 下限 < 上限 < fs/2."));
    SetFieldToolTip(algorithm_form, this->snapshotWindowSpin_,
                    I18N("快照窗口大小, 用于协方差指数平均. 值越小扫描响应越快, "
                         "声音停止后热点消失越快; 值越大越平滑."));
    SetFieldToolTip(algorithm_form, this->covarianceIndexSpin_,
                    I18N("协方差矩阵平均系数, 范围 [0, 1)."));
    auto *algorithm_buttons = new QHBoxLayout;
    auto *read_button = new QPushButton(I18N("读取"));
    auto *check_button = new QPushButton(I18N("检查"));
    read_button->setToolTip(I18N("读取服务端当前算法参数并刷新本页."));
    check_button->setToolTip(I18N("请求服务端检查当前参数, 不重启波束形成器."));
    algorithm_buttons->addWidget(read_button);
    algorithm_buttons->addWidget(check_button);
    algorithm_buttons->addStretch(1);
    algorithm_form->addRow(algorithm_buttons);
    this->algorithmStatusLabel_ = MakeHint(
        I18N("读取/检查 会立即请求服务器. 修改后点击底部 应用 保存并下发参数."));
    algorithm_form->addRow(this->algorithmStatusLabel_);
    algorithm_layout->addWidget(algorithm_panel);

    auto *scan_panel = new PanelCard(I18N("空间扫描"));
    auto *scan_form = MakeFormLayout();
    scan_panel->contentLayout()->addLayout(scan_form);
    this->config_.scanAlgorithm = QStringLiteral("cbf");
    this->scanPointsSpin_ = MakeSpin(1, 10000, this->config_.scanPointsHalf);
    const double scan_alt_min_min =
        std::max(1.0, std::min(this->serverLimits_.minScanAltDeg, 90.0));
    this->scanAltMinSpin_ = MakeDoubleSpin(
        scan_alt_min_min, 90.0, this->config_.scanAltMinDeg, QStringLiteral(" °"));
    this->scanTaperCombo_ = new QComboBox;
    this->scanTaperCombo_->addItem(QStringLiteral("Chebyshev"), QStringLiteral("chebyshev"));
    this->scanTaperCombo_->addItem(I18N("无 (均匀)"), QStringLiteral("none"));
    const int taper_index = this->scanTaperCombo_->findData(this->config_.scanTaper);
    this->scanTaperCombo_->setCurrentIndex(taper_index >= 0 ? taper_index : 0);
    scan_form->addRow(I18N("扫描加权"), this->scanTaperCombo_);
    scan_form->addRow(I18N("扫描点数"), this->scanPointsSpin_);
    scan_form->addRow(I18N("最低俯仰角"), this->scanAltMinSpin_);
    this->scanWeightingCombo_ = new QComboBox;
    this->scanWeightingCombo_->addItem(I18N("Z (不记权)"), QStringLiteral("Z"));
    this->scanWeightingCombo_->addItem(QStringLiteral("A"), QStringLiteral("A"));
    this->scanWeightingCombo_->addItem(QStringLiteral("B"), QStringLiteral("B"));
    const int weighting_index =
        this->scanWeightingCombo_->findData(this->config_.scanWeighting);
    this->scanWeightingCombo_->setCurrentIndex(weighting_index >= 0 ? weighting_index : 0);
    scan_form->addRow(I18N("频率计权"), this->scanWeightingCombo_);
    this->sensitivityEdit_ = new QLineEdit;
    this->sensitivityEdit_->setReadOnly(true);
    this->sensitivityEdit_->setEnabled(false);
    this->sensitivityEdit_->setText(QStringLiteral("-"));
    this->opAmpGainEdit_ = new QLineEdit;
    this->opAmpGainEdit_->setReadOnly(true);
    this->opAmpGainEdit_->setEnabled(false);
    this->opAmpGainEdit_->setText(QStringLiteral("-"));
    scan_form->addRow(I18N("麦克风灵敏度"), this->sensitivityEdit_);
    scan_form->addRow(I18N("运放增益"), this->opAmpGainEdit_);
    SetFieldToolTip(scan_form, this->scanTaperCombo_,
                    I18N("CBF 扫描幅度加权: Chebyshev 默认 30 dB 旁瓣衰减. 修改后重新开启扫描生效."));
    SetFieldToolTip(scan_form, this->scanPointsSpin_,
                    I18N("服务器斐波那契网格的 points(half) 参数, 默认 100. 普通使用无需修改."));
    SetFieldToolTip(scan_form, this->scanAltMinSpin_,
                    I18N("扫描半球最低俯仰角, 默认 15 度. 低于该角度的点不生成."));
    SetFieldToolTip(scan_form, this->scanWeightingCombo_,
                    I18N("扫描 SPL 频率计权 (IEC 61672): Z 不记权, A/B 计权. "
                         "修改后重新开启扫描生效."));
    SetFieldToolTip(scan_form, this->sensitivityEdit_,
                    I18N("来自服务端阵列配置的 1 kHz 麦克风灵敏度, dB re 1 V/Pa RMS (只读)."));
    SetFieldToolTip(scan_form, this->opAmpGainEdit_,
                    I18N("来自服务端阵列配置的麦克风到 ADC 电压增益, V/V (只读)."));
    auto *scan_note = MakeHint(
        I18N("服务器空间扫描固定使用 CBF. 默认 Chebyshev / Z 计权 / 100 / 15 度. 扫描开启时修改并应用会自动重启扫描."));
    scan_form->addRow(scan_note);
    algorithm_layout->addWidget(scan_panel);
    algorithm_layout->addStretch(1);
    tabs->addTab(WrapSettingsPage(algorithm_page), I18N("算法与扫描"));

    auto *performance_page = new QWidget;
    performance_page->setObjectName(QStringLiteral("settingsPage"));
    auto *performance_layout = new QVBoxLayout(performance_page);
    performance_layout->setContentsMargins(10, 10, 10, 10);
    performance_layout->setSpacing(8);

    auto *performance_panel = new PanelCard(I18N("控制策略"));
    auto *performance_row = new QHBoxLayout;
    performance_row->setContentsMargins(0, 0, 0, 0);
    performance_row->setSpacing(8);
    this->mutualExclusionSwitch_ = new ToggleSwitch;
    this->mutualExclusionSwitch_->setCheckedImmediately(this->config_.mutualExclusion);
    connect(this->mutualExclusionSwitch_, &QAbstractButton::toggled,
            this, [this](bool checked)
            {
                this->config_.mutualExclusion = checked;
                emit this->mutualExclusionChanged(checked);
            });
    const QString mutual_exclusion_tooltip = I18N(
        "开启后，切换右侧界面时自动执行互斥控制：切换到 输出波形 会关闭空间扫描，"
        "并恢复此前开启的波束形成器；切换回 空间扫描 会停止波束形成器，"
        "并恢复此前开启的空间扫描。切换后等待约 400 ms 稳定才开始执行，"
        "快速来回切换不会改变当前设置；波束形成器录制期间会跳过停止波束形成器，"
        "空间扫描录制期间会跳过关闭空间扫描。");
    this->mutualExclusionSwitch_->setToolTip(mutual_exclusion_tooltip);
    auto *mutual_exclusion_label = new QLabel(I18N("互斥模式"));
    mutual_exclusion_label->setToolTip(mutual_exclusion_tooltip);
    performance_row->addWidget(mutual_exclusion_label);
    performance_row->addWidget(this->mutualExclusionSwitch_);
    performance_row->addStretch(1);
    performance_panel->contentLayout()->addLayout(performance_row);
    performance_panel->contentLayout()->addWidget(MakeHint(
        I18N("切换页面时自动关闭另一模式并恢复当前模式.")));
    performance_layout->addWidget(performance_panel);

    auto *power_panel = new PanelCard(I18N("服务器性能模式"));
    auto *power_row = new QHBoxLayout;
    power_row->setContentsMargins(0, 0, 0, 0);
    power_row->setSpacing(8);
    this->powerModeCombo_ = new QComboBox;
    this->powerModeCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    this->powerModeCombo_->addItem(I18N("性能"), QStringLiteral("performance"));
    this->powerModeCombo_->addItem(I18N("均衡"), QStringLiteral("balanced"));
    this->powerModeCombo_->addItem(I18N("低功耗"), QStringLiteral("low_power"));
    const int power_index = this->powerModeCombo_->findData(this->config_.powerMode);
    if (power_index >= 0)
        this->powerModeCombo_->setCurrentIndex(power_index);
    this->powerApplyButton_ = new QPushButton(I18N("应用"));
    this->powerApplyButton_->setProperty("accent", true);
    power_row->addWidget(this->powerModeCombo_, 1);
    power_row->addWidget(this->powerApplyButton_);
    power_panel->contentLayout()->addLayout(power_row);
    power_panel->contentLayout()->addWidget(MakeHint(
        I18N("调整运行速率，下次启动自动恢复上次选择.")));
    this->powerMessageLabel_ = new QLabel;
    this->powerMessageLabel_->setWordWrap(true);
    this->powerMessageLabel_->setVisible(false);
    power_panel->contentLayout()->addWidget(this->powerMessageLabel_);
    connect(this->powerModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index)
            {
                if (index < 0 || this->powerModeCombo_ == nullptr)
                    return;
                const QString mode = this->powerModeCombo_->itemData(index).toString();
                this->powerModeDirty_ = !mode.isEmpty() &&
                                        mode != this->powerServerMode_;
                if (this->powerMessageLabel_ != nullptr)
                    this->powerMessageLabel_->setVisible(false);
                this->updatePowerModeControls();
            });
    connect(this->powerApplyButton_, &QPushButton::clicked, this, [this]()
            {
                if (this->powerModeCombo_ == nullptr || !this->serverReady_ ||
                    !this->powerStatusValid_ || this->powerModePending_)
                    return;
                const QString mode =
                    this->powerModeCombo_->currentData().toString();
                if (mode.isEmpty() || mode == this->powerServerMode_)
                    return;
                this->powerModePending_ = true;
                this->powerModeRequested_ = mode;
                if (this->powerMessageLabel_ != nullptr)
                    this->powerMessageLabel_->setVisible(false);
                this->updatePowerModeControls();
                emit this->powerModeRequested(mode);
            });
    performance_layout->addWidget(power_panel);

    auto *standby_panel = new PanelCard(I18N("待机模式"));
    auto *standby_row = new QHBoxLayout;
    standby_row->setContentsMargins(0, 0, 0, 0);
    standby_row->setSpacing(8);
    this->standbySwitch_ = new ToggleSwitch;
    standby_row->addWidget(this->standbySwitch_);
    standby_row->addStretch(1);
    standby_panel->contentLayout()->addLayout(standby_row);
    standby_panel->contentLayout()->addWidget(MakeHint(
        I18N("开启后关闭 FPGA 电源，关闭后重新上电并重启服务器.")));
    this->standbyMessageLabel_ = new QLabel;
    this->standbyMessageLabel_->setWordWrap(true);
    this->standbyMessageLabel_->setVisible(false);
    standby_panel->contentLayout()->addWidget(this->standbyMessageLabel_);
    connect(this->standbySwitch_, &QAbstractButton::clicked, this, [this](bool checked)
            {
                this->handleStandbyAction(checked ? QStringLiteral("enter_standby")
                                                  : QStringLiteral("exit_standby"));
            });
    this->standbyPollTimer_ = new QTimer(this);
    this->standbyPollTimer_->setInterval(1000);
    connect(this->standbyPollTimer_, &QTimer::timeout, this, [this]()
            { this->refreshStandbyStatus(); });
    performance_layout->addWidget(standby_panel);
    performance_layout->addStretch(1);
    this->performanceTabIndex_ =
        tabs->addTab(WrapSettingsPage(performance_page), I18N("性能与功耗"));

    auto *developer_page = new QWidget;
    developer_page->setObjectName(QStringLiteral("settingsPage"));
    auto *developer_layout = new QVBoxLayout(developer_page);
    developer_layout->setContentsMargins(10, 10, 10, 10);
    developer_layout->setSpacing(8);
    auto *developer_panel = new PanelCard(I18N("开发者"));
    auto *developer_form = MakeFormLayout();
    developer_panel->contentLayout()->addLayout(developer_form);
    auto *mock_button = new QPushButton(I18N("本地 Mock"));
    mock_button->setProperty("accent", true);
    mock_button->setIcon(beamedge::client::makeSvgIcon(
        QStringLiteral(":/icons/action/mock.svg"), QColor(255, 255, 255), 16));
    mock_button->setIconSize(QSize(16, 16));
    mock_button->setToolTip(I18N("连接本地 mock 127.0.0.1:18080, 用于无板卡联调."));
    developer_form->addRow(I18N("本地联调"), mock_button);
    developer_form->addRow(MakeHint(
        I18N("本地 Mock 连接 127.0.0.1:18080. 需要先启动 beamedge mock 服务.")));
    developer_layout->addWidget(developer_panel);
    developer_layout->addStretch(1);

    auto *software_page = new QWidget;
    software_page->setObjectName(QStringLiteral("settingsPage"));
    auto *software_layout = new QVBoxLayout(software_page);
    software_layout->setContentsMargins(10, 10, 10, 10);
    software_layout->setSpacing(8);
    auto *interface_panel = new PanelCard(I18N("界面"));
    auto *interface_form = MakeFormLayout();
    interface_panel->contentLayout()->addLayout(interface_form);
    this->languageCombo_ = new QComboBox;
    this->languageCombo_->addItem(QStringLiteral("中文"), QStringLiteral("zh"));
    this->languageCombo_->addItem(QStringLiteral("English"), QStringLiteral("en"));
    const QString language = I18n::language();
    const int language_index = this->languageCombo_->findData(language);
    this->languageCombo_->setCurrentIndex(language_index >= 0 ? language_index : 0);
    const bool dark_theme = beamedge::client::darkTheme();
    this->themeSwitch_ = new ToggleSwitch;
    this->themeSwitch_->setCheckedImmediately(dark_theme);
    this->themeValueLabel_ = new QLabel(dark_theme ? I18N("深色") : I18N("浅色"));
    auto *theme_row = new QHBoxLayout;
    theme_row->setContentsMargins(0, 0, 0, 0);
    theme_row->setSpacing(8);
    theme_row->addWidget(this->themeSwitch_);
    theme_row->addWidget(this->themeValueLabel_);
    theme_row->addStretch(1);
    this->checkUpdatesCheck_ = new ToggleSwitch;
    this->checkUpdatesCheck_->setCheckedImmediately(this->config_.checkUpdatesOnStartup);
    connect(this->checkUpdatesCheck_, &QAbstractButton::toggled,
            this, [this](bool checked)
            {
                this->config_.checkUpdatesOnStartup = checked;
                this->config_.hasUiSettings = true;
                this->markDirty();
            });
    interface_form->addRow(I18N("语言"), this->languageCombo_);
    interface_form->addRow(I18N("主题"), theme_row);
    interface_form->addRow(I18N("启动时检查更新"), this->checkUpdatesCheck_);
    interface_form->addRow(MakeHint(I18N("语言、主题和启动时检查更新修改后立即生效.")));
    connect(this->languageCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int)
            {
                const QString language = this->languageCombo_->currentData().toString();
                if (language.isEmpty())
                    return;
                this->config_.language = language;
                this->config_.hasUiSettings = true;
                if (language != I18n::language())
                    I18n::setLanguage(language);
            });
    connect(this->themeSwitch_, &QAbstractButton::toggled, this, [this](bool checked)
            {
                this->themeValueLabel_->setText(checked ? I18N("深色") : I18N("浅色"));
                this->markDirty();
                const QString theme = checked ? QStringLiteral("dark")
                                              : QStringLiteral("light");
                this->config_.theme = theme;
                this->config_.hasUiSettings = true;
                QSettings().setValue(QStringLiteral("ui/theme"), theme);
                qApp->setStyleSheet(beamedge::client::appStyleSheet(checked));
            });
    software_layout->addWidget(interface_panel);
    software_layout->addStretch(1);
    this->softwareTabIndex_ = tabs->addTab(WrapSettingsPage(software_page), I18N("软件设置"));
    tabs->addTab(WrapSettingsPage(developer_page), I18N("开发者"));

    connect(mock_button, &QPushButton::clicked, this, &SettingsDialog::mockConnectRequested);

    layout->addWidget(tabs, 1);

    auto *buttons = new QDialogButtonBox;
    this->applyButton_ = buttons->addButton(I18N("应用"), QDialogButtonBox::AcceptRole);
    this->applyButton_->setProperty("accent", true);
    QPushButton *close_button = buttons->addButton(I18N("关闭"), QDialogButtonBox::RejectRole);
    close_button->setToolTip(I18N("关闭设置窗口; 未应用修改的字段会丢弃."));
    layout->addWidget(buttons);

    connect(read_button, &QPushButton::clicked, this, &SettingsDialog::readAlgorithmRequested);
    connect(check_button, &QPushButton::clicked, this, &SettingsDialog::checkAlgorithmRequested);
    connect(this->historySpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int history)
            {
                this->defaultWindowSpin_->setMaximum(std::max(1, std::min(120, history)));
            });
    this->defaultWindowSpin_->setMaximum(std::max(1, std::min(120, this->historySpin_->value())));
    this->defaultWindowSpin_->setValue(
        std::min(this->config_.defaultWindowSeconds, this->defaultWindowSpin_->maximum()));
    connect(browse_button, &QPushButton::clicked, this, &SettingsDialog::browseRecordingDirectory);
    connect(buttons, &QDialogButtonBox::accepted, this, [this]()
            {
                if (!this->applying_)
                    emit this->applyRequested();
            });
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
    auto update_apply_visibility = [this](int index)
    {
        if (this->applyButton_ != nullptr)
            this->applyButton_->setVisible(index != this->softwareTabIndex_ &&
                                           index != this->performanceTabIndex_);
    };
    connect(tabs, &QTabWidget::currentChanged, this, update_apply_visibility);
    connect(tabs, &QTabWidget::currentChanged, this, [this](int index)
            {
                this->updateStandbyPollState();
                if (index == this->performanceTabIndex_)
                    this->refreshStandbyStatus();
                QTimer::singleShot(0, this, [this]()
                                   { this->fitHeightToCurrentTab(); });
            });
    update_apply_visibility(tabs->currentIndex());
    this->updatePowerModeControls();
    this->updateStandbyUi();

    for (QSpinBox *spin : this->findChildren<QSpinBox *>())
        connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), this, &SettingsDialog::markDirty);
    for (QDoubleSpinBox *spin : this->findChildren<QDoubleSpinBox *>())
        connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &SettingsDialog::markDirty);
    for (QComboBox *combo : this->findChildren<QComboBox *>())
        connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SettingsDialog::markDirty);
    for (QLineEdit *edit : this->findChildren<QLineEdit *>())
        connect(edit, &QLineEdit::textEdited, this, &SettingsDialog::markDirty);
}

void beamedge::client::SettingsDialog::browseRecordingDirectory()
{
    const QString directory = QFileDialog::getExistingDirectory(
        this, I18N("选择录制目录"), this->recordingDirectoryEdit_->text());
    if (!directory.isEmpty())
        this->recordingDirectoryEdit_->setText(directory);
}

beamedge::client::AlgorithmValues beamedge::client::SettingsDialog::currentAlgorithmValues() const
{
    AlgorithmValues values;
    values.samplingFrequency = this->samplingFrequencySpin_->value();
    values.waveVelocity = this->waveVelocitySpin_->value();
    values.lowerFrequency = this->lowerFrequencySpin_->value();
    values.upperFrequency = this->upperFrequencySpin_->value();
    values.snapshotWindow = this->snapshotWindowSpin_->value();
    values.covarianceAverage = this->covarianceIndexSpin_->value();
    return values;
}

void beamedge::client::SettingsDialog::setAlgorithmValues(const AlgorithmValues &values)
{
    const auto set_value = [](QDoubleSpinBox *spin, double value)
    {
        if (value < spin->minimum())
            spin->setMinimum(value);
        if (value > spin->maximum())
            spin->setMaximum(value);
        const QSignalBlocker blocker(spin);
        spin->setValue(value);
    };

    set_value(this->samplingFrequencySpin_, values.samplingFrequency);
    set_value(this->waveVelocitySpin_, values.waveVelocity);
    set_value(this->lowerFrequencySpin_, values.lowerFrequency);
    set_value(this->upperFrequencySpin_, values.upperFrequency);
    set_value(this->snapshotWindowSpin_, values.snapshotWindow);
    set_value(this->covarianceIndexSpin_, values.covarianceAverage);
    this->algorithmValues_ = values;
    this->markDirty();
}

void beamedge::client::SettingsDialog::setAlgorithmStatus(const QString &text)
{
    if (this->algorithmStatusLabel_ != nullptr)
        this->algorithmStatusLabel_->setText(text);
}

void beamedge::client::SettingsDialog::setHardwareSamplingFrequency(double hardwareFs,
                                                                    double configuredFs)
{
    if (this->hardwareFsLabel_ == nullptr)
        return;
    const bool valid = hardwareFs > 0.0 && configuredFs > 0.0;
    this->hardwareFsLabel_->setText(
        valid ? I18N("实际硬件分频: %1 Hz").arg(hardwareFs, 0, 'f', 3) : I18N("实际硬件分频: -"));
    this->hardwareFsLabel_->setToolTip(
        valid ? I18N("服务端 hardware_fs 返回的真实采样率: %1 Hz (配置 fs=%2 Hz)")
                    .arg(hardwareFs, 0, 'f', 3)
                    .arg(configuredFs, 0, 'f', 1)
              : I18N("等待服务端返回 hardware_fs 实际采样率."));
}

void beamedge::client::SettingsDialog::setScanWeighting(const QString &weighting)
{
    if (this->scanWeightingCombo_ == nullptr)
        return;
    const QString normalized = weighting.trimmed().toUpper();
    const int index = this->scanWeightingCombo_->findData(normalized);
    if (index < 0)
        return;
    const QSignalBlocker blocker(this->scanWeightingCombo_);
    this->scanWeightingCombo_->setCurrentIndex(index);
}

void beamedge::client::SettingsDialog::setScanSettings(int pointsHalf,
                                                       double altMinDeg,
                                                       const QString &algorithm,
                                                       const QString &taper,
                                                       const QString &weighting)
{
    if (this->scanPointsSpin_ != nullptr)
    {
        const QSignalBlocker blocker(this->scanPointsSpin_);
        this->scanPointsSpin_->setValue(std::max(1, std::min(10000, pointsHalf)));
    }
    if (this->scanAltMinSpin_ != nullptr)
    {
        if (altMinDeg < this->scanAltMinSpin_->minimum())
            this->scanAltMinSpin_->setMinimum(altMinDeg);
        if (altMinDeg > this->scanAltMinSpin_->maximum())
            this->scanAltMinSpin_->setMaximum(altMinDeg);
        const QSignalBlocker blocker(this->scanAltMinSpin_);
        this->scanAltMinSpin_->setValue(altMinDeg);
    }
    Q_UNUSED(algorithm);
    if (this->scanTaperCombo_ != nullptr)
    {
        const int index = this->scanTaperCombo_->findData(taper);
        if (index >= 0)
        {
            const QSignalBlocker blocker(this->scanTaperCombo_);
            this->scanTaperCombo_->setCurrentIndex(index);
        }
    }
    this->setScanWeighting(weighting);
}

void beamedge::client::SettingsDialog::setCalibrationValues(double sensitivityDb,
                                                             bool sensitivityValid,
                                                             double gain,
                                                             bool gainValid)
{
    if (this->sensitivityEdit_ != nullptr)
    {
        this->sensitivityEdit_->setText(
            sensitivityValid
                ? QStringLiteral("%1 dB re 1 V/Pa").arg(sensitivityDb, 0, 'f', 2)
                : QStringLiteral("-"));
    }
    if (this->opAmpGainEdit_ != nullptr)
    {
        this->opAmpGainEdit_->setText(
            gainValid ? QStringLiteral("%1 V/V").arg(gain, 0, 'f', 2)
                      : QStringLiteral("-"));
    }
}

void beamedge::client::SettingsDialog::setCurrentTab(int index)
{
    if (this->tabs_ != nullptr)
        this->tabs_->setCurrentIndex(index);
}

void beamedge::client::SettingsDialog::accept()
{
    if (this->applyChanges())
        QDialog::accept();
}

bool beamedge::client::SettingsDialog::applyChanges()
{
    const QString host = this->hostEdit_->text().trimmed();
    const QString directory = QDir::cleanPath(this->recordingDirectoryEdit_->text().trimmed());
    if (!isValidHost(host))
    {
        QMessageBox::warning(this, I18N("设置"),
                             I18N("板卡地址格式无效"));
        return false;
    }
    if (directory.isEmpty() || directory == QStringLiteral("."))
    {
        QMessageBox::warning(this, I18N("设置"), I18N("录制目录不能为空"));
        return false;
    }

    const double fs = this->samplingFrequencySpin_->value();
    const double velocity = this->waveVelocitySpin_->value();
    const double lower = this->lowerFrequencySpin_->value();
    const double upper = this->upperFrequencySpin_->value();
    const double snapshot = this->snapshotWindowSpin_->value();
    const double covariance = this->covarianceIndexSpin_->value();
    if (fs <= 0.0 || velocity <= 0.0 || lower <= 0.0 || upper <= lower ||
        upper >= fs / 2.0 || snapshot < 1.0 || covariance < 0.0 || covariance >= 1.0)
    {
        QMessageBox::warning(
            this, I18N("设置"),
            I18N("算法参数无效: 需要 0 < 下限 < 上限 < fs/2, 声速 > 0, "
                           "快照 >= 1, 协方差在 [0,1)."));
        return false;
    }

    this->config_.host = host;
    this->config_.port = static_cast<quint16>(this->portSpin_->value());
    this->config_.updatePort = static_cast<quint16>(this->updatePortSpin_->value());
    this->config_.connectTimeoutMs = this->connectTimeoutSpin_->value();
    this->config_.commandTimeoutMs = this->commandTimeoutSpin_->value();
    this->config_.autoReconnect = this->autoReconnectCheck_->isChecked();
    this->config_.checkUpdatesOnStartup = this->checkUpdatesCheck_->isChecked();
    this->config_.mutualExclusion = this->mutualExclusionSwitch_ != nullptr &&
                                    this->mutualExclusionSwitch_->isChecked();
    this->config_.historySeconds = this->historySpin_->value();
    this->config_.defaultWindowSeconds = this->defaultWindowSpin_->value();
    this->config_.beamQueueFrames = this->beamQueueSpin_->value();
    this->config_.scanPointsHalf = this->scanPointsSpin_->value();
    this->config_.scanAltMinDeg = this->scanAltMinSpin_->value();
    this->config_.scanAlgorithm = QStringLiteral("cbf");
    this->config_.scanTaper = this->scanTaperCombo_->currentData().toString();
    this->config_.scanWeighting = this->scanWeightingCombo_->currentData().toString();
    this->config_.recordingDirectory = directory;
    this->config_.recordingBitDepth = this->recordingBitDepthCombo_->currentData().toInt();
    if (this->languageCombo_ != nullptr)
    {
        const QString language = this->languageCombo_->currentData().toString();
        if (!language.isEmpty())
        {
            this->config_.language = language;
            this->config_.hasUiSettings = true;
            if (language != I18n::language())
                I18n::setLanguage(language);
        }
    }
    if (this->themeSwitch_ != nullptr)
    {
        const QString theme = this->themeSwitch_->isChecked()
                                  ? QStringLiteral("dark")
                                  : QStringLiteral("light");
        this->config_.theme = theme;
        this->config_.hasUiSettings = true;
        const bool dark = theme == QStringLiteral("dark");
        if (dark != beamedge::client::darkTheme())
            qApp->setStyleSheet(beamedge::client::appStyleSheet(dark));
        QSettings().setValue(QStringLiteral("ui/theme"), theme);
    }

    const AlgorithmValues algorithm_values = this->currentAlgorithmValues();
    const bool algorithm_changed = !SameAlgorithmValues(algorithm_values, this->algorithmValues_);
    this->algorithmValues_ = algorithm_values;
    this->config_.algorithmSamplingFrequency = algorithm_values.samplingFrequency;
    this->config_.algorithmWaveVelocity = algorithm_values.waveVelocity;
    this->config_.algorithmLowerFrequency = algorithm_values.lowerFrequency;
    this->config_.algorithmUpperFrequency = algorithm_values.upperFrequency;
    this->config_.algorithmSnapshotWindow = algorithm_values.snapshotWindow;
    this->config_.algorithmCovarianceAverage = algorithm_values.covarianceAverage;
    if (algorithm_changed || this->config_.hasAlgorithmSettings)
        this->config_.hasAlgorithmSettings = true;
    return true;
}

void beamedge::client::SettingsDialog::setServerReady(bool ready)
{
    const bool was_ready = this->serverReady_;
    this->serverReady_ = ready;
    this->updatePowerModeControls();
    if (this->algorithmPage_ != nullptr)
        this->algorithmPage_->setEnabled(ready);
    if (this->algorithmStatusLabel_ != nullptr)
    {
        if (!ready)
        {
            this->algorithmStatusLabel_->setText(
                I18N("服务器身份未确认, 算法与扫描设置暂不可修改."));
        }
        else if (!was_ready)
        {
            this->algorithmStatusLabel_->setText(
                I18N("读取/检查 会立即请求服务器. 修改后点击底部 应用 保存并下发参数."));
        }
    }
}

void beamedge::client::SettingsDialog::setPowerStatus(const QString &mode, bool valid)
{
    if (valid && this->powerModePending_ && mode != this->powerModeRequested_)
        return;
    if (!valid || mode.isEmpty())
    {
        this->powerStatusValid_ = false;
        this->updatePowerModeControls();
        return;
    }
    this->powerStatusValid_ = true;
    this->powerServerMode_ = mode;
    if (this->powerModePending_ && mode == this->powerModeRequested_)
    {
        this->powerModePending_ = false;
        this->powerModeDirty_ = false;
        this->powerModeApplied_ = true;
        this->powerAppliedMode_ = mode;
        if (this->powerMessageLabel_ != nullptr)
            this->powerMessageLabel_->setVisible(false);
    }
    if (this->powerModeCombo_ != nullptr)
    {
        if (!this->powerModeDirty_)
        {
            const int index = this->powerModeCombo_->findData(mode);
            if (index >= 0)
            {
                const QSignalBlocker blocker(this->powerModeCombo_);
                this->powerModeCombo_->setCurrentIndex(index);
            }
        }
        const QString selected = this->powerModeCombo_->currentData().toString();
        this->powerModeDirty_ = !selected.isEmpty() &&
                                selected != this->powerServerMode_;
    }
    this->updatePowerModeControls();
}

void beamedge::client::SettingsDialog::setPowerModeError(const QString &message)
{
    this->powerModePending_ = false;
    if (this->powerMessageLabel_ != nullptr)
    {
        this->powerMessageLabel_->setText(
            message.isEmpty() ? I18N("切换性能模式失败")
                              : I18N("切换性能模式失败: ") + message);
        this->powerMessageLabel_->setVisible(true);
    }
    this->updatePowerModeControls();
}

void beamedge::client::SettingsDialog::updatePowerModeControls()
{
    const bool ready = this->serverReady_ && this->powerStatusValid_ &&
                       !this->powerModePending_;
    if (this->powerModeCombo_ != nullptr)
        this->powerModeCombo_->setEnabled(ready);
    if (this->powerApplyButton_ != nullptr)
    {
        this->powerApplyButton_->setEnabled(ready);
        if (this->powerModePending_)
        {
            this->powerApplyButton_->setIcon(QIcon());
            this->powerApplyButton_->setText(I18N("应用中..."));
        }
        else
        {
            const QString selected = this->powerModeCombo_ != nullptr
                                         ? this->powerModeCombo_->currentData().toString()
                                         : QString();
            const bool applied = ready && this->powerModeApplied_ &&
                                 !this->powerModeDirty_ &&
                                 selected == this->powerAppliedMode_ &&
                                 selected == this->powerServerMode_;
            this->powerApplyButton_->setText(I18N("应用"));
            if (applied)
            {
                this->powerApplyButton_->setIcon(beamedge::client::makeSvgIcon(
                    QStringLiteral(":/icons/action/apply.svg"),
                    QColor(255, 255, 255), 16));
                this->powerApplyButton_->setIconSize(QSize(16, 16));
            }
            else
            {
                this->powerApplyButton_->setIcon(QIcon());
            }
        }
    }
}

void beamedge::client::SettingsDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    this->updateStandbyPollState();
    if (this->tabs_ != nullptr && this->tabs_->currentIndex() == this->performanceTabIndex_)
        this->refreshStandbyStatus();
    QTimer::singleShot(0, this, [this]()
                       { this->fitHeightToCurrentTab(); });
}

void beamedge::client::SettingsDialog::fitHeightToCurrentTab()
{
    if (this->tabs_ == nullptr || !this->isVisible())
        return;
    auto *scroll = qobject_cast<QScrollArea *>(this->tabs_->currentWidget());
    if (scroll == nullptr || scroll->widget() == nullptr)
        return;
    QWidget *page = scroll->widget();
    QLayout *page_layout = page->layout();
    if (page_layout == nullptr)
        return;
    page_layout->activate();
    const int width = std::max(1, scroll->width() - 2);
    int content_height = page_layout->hasHeightForWidth()
                             ? page_layout->totalHeightForWidth(width)
                             : page_layout->totalSizeHint().height();
    if (content_height <= 0)
        content_height = page_layout->sizeHint().height();
    const int chrome = std::max(0, this->height() - scroll->height());
    int desired = chrome + content_height + 2;
    QScreen *screen = this->screen() != nullptr ? this->screen()
                                                : QGuiApplication::primaryScreen();
    if (screen != nullptr)
        desired = std::min(desired, std::max(300, screen->availableGeometry().height() - 80));
    desired = std::max(desired, this->minimumSizeHint().height());
    if (this->height() != desired)
        this->resize(this->width(), desired);
}

void beamedge::client::SettingsDialog::updateStandbyPollState()
{
    if (this->standbyPollTimer_ == nullptr)
        return;
    const bool active = this->isVisible() && this->tabs_ != nullptr &&
                        this->tabs_->currentIndex() == this->performanceTabIndex_;
    if (active)
    {
        if (!this->standbyPollTimer_->isActive())
            this->standbyPollTimer_->start();
    }
    else
    {
        this->standbyPollTimer_->stop();
    }
}

void beamedge::client::SettingsDialog::refreshStandbyStatus()
{
    if (!this->isVisible() || this->standbyRequestInFlight_)
        return;
    this->standbyRequestInFlight_ = true;
    this->updateStandbyUi();
    emit this->standbyStatusRefreshRequested();
}

void beamedge::client::SettingsDialog::handleStandbyAction(const QString &cmd)
{
    if (cmd != QStringLiteral("enter_standby") &&
        cmd != QStringLiteral("exit_standby"))
        return;
    if (this->standbyRequestInFlight_ || this->standbyActionPending_)
    {
        this->updateStandbyUi();
        return;
    }
    if (this->config_.updateToken.trimmed().isEmpty())
    {
        QMessageBox::warning(
            this, I18N("待机模式"),
            I18N("未配置升级令牌，请先在 设备管理 -> 服务器升级 -> 升级设置 中填写升级令牌."));
        this->updateStandbyUi();
        return;
    }
    const bool entering = cmd == QStringLiteral("enter_standby");
    const QString title = entering ? I18N("进入待机") : I18N("退出待机");
    const QString question =
        entering ? I18N("进入待机会停止服务器并关闭 FPGA 与采样板电源。"
                        "之后可通过“退出待机”重新上电，是否继续？")
                 : I18N("退出待机会重新上电 FPGA 并重启服务器，是否继续？");
    if (!ShowStandbyConfirmation(this, title, question, I18N("继续")))
    {
        this->updateStandbyUi();
        return;
    }
    this->standbyTransientError_.clear();
    this->standbyRequestInFlight_ = true;
    this->standbyActionPending_ = true;
    this->standbyActionCommand_ = cmd;
    this->updateStandbyUi();
    emit this->standbyActionRequested(cmd);
}

void beamedge::client::SettingsDialog::handleStandbyResult(bool ok, int error,
                                                           const QString &cmd,
                                                           const QString &info,
                                                           const QJsonObject &params)
{
    this->standbyRequestInFlight_ = false;
    if (this->standbyActionPending_ && cmd == this->standbyActionCommand_)
        this->standbyActionPending_ = false;

    if (params.contains(QStringLiteral("state")))
    {
        this->standbyState_ = StandbyStatusField(params, "state");
        this->standbyGpio_ = StandbyStatusField(params, "gpio");
        this->standbyNextAllowedSec_ = StandbyNumericField(
            params, "next_standby_allowed_in_sec", this->standbyNextAllowedSec_);
        this->standbyLastError_ = StandbyStatusField(params, "last_error");
    }

    if (!ok)
    {
        if (cmd == QStringLiteral("get_standby_status"))
        {
            this->standbyState_.clear();
            this->standbyGpio_.clear();
            this->standbyTransientError_ = error < 0
                ? I18N("待机服务不可用")
                : I18N("待机控制失败: ") + info;
        }
        else
        {
            if (error < 0)
                this->standbyTransientError_ = I18N("待机服务连接失败: ") + info;
            else if (error == 5)
                this->standbyTransientError_ = I18N("设备忙: 升级或待机切换进行中");
            else if (error == 7)
                this->standbyTransientError_ = I18N("升级令牌无效，请检查设备管理 -> 服务器升级 -> 升级设置.");
            else if (error == 8)
                this->standbyTransientError_ = I18N("服务器升级进行中，暂不可切换待机模式.");
            else if (error == 3)
                this->standbyTransientError_ = I18N("参数无效");
            else
                this->standbyTransientError_ = I18N("待机控制失败: ") + info;
        }
    }
    else
    {
        this->standbyTransientError_.clear();
        if (cmd != QStringLiteral("get_standby_status") &&
            !params.contains(QStringLiteral("state")))
        {
            if (cmd == QStringLiteral("enter_standby"))
                this->standbyState_ = QStringLiteral("entering_standby");
            else if (cmd == QStringLiteral("exit_standby"))
                this->standbyState_ = QStringLiteral("exiting_standby");
        }
    }
    this->updateStandbyUi();
}

void beamedge::client::SettingsDialog::updateStandbyUi()
{
    const bool transitioning = StandbyTransitioning(this->standbyState_);
    if (this->standbyPollTimer_ != nullptr)
        this->standbyPollTimer_->setInterval(transitioning ? 500 : 2000);
    const bool known = !this->standbyState_.isEmpty();
    if (this->standbySwitch_ != nullptr)
    {
        bool checked = false;
        if (this->standbyActionPending_ &&
            !this->standbyActionCommand_.isEmpty())
            checked = this->standbyActionCommand_ == QStringLiteral("enter_standby");
        else if (transitioning)
            checked = this->standbyState_ == QStringLiteral("entering_standby") ||
                      this->standbyState_ == QStringLiteral("restarting_fpga");
        else if (this->standbyState_ == QStringLiteral("standby"))
            checked = true;
        else if (this->standbyState_ == QStringLiteral("error"))
            checked = this->standbyGpio_ == QStringLiteral("0");

        bool enabled = false;
        if (known && !transitioning && !this->standbyRequestInFlight_ &&
            !this->standbyActionPending_)
        {
            if (this->standbyState_ == QStringLiteral("running"))
                enabled = this->standbyNextAllowedSec_ <= 0.0;
            else if (this->standbyState_ == QStringLiteral("standby") ||
                     this->standbyState_ == QStringLiteral("error"))
                enabled = true;
        }
        this->standbySwitch_->setEnabled(enabled);
        this->standbySwitch_->setCheckedImmediately(checked);
    }

    if (this->standbyMessageLabel_ != nullptr)
    {
        QString message;
        if (!this->standbyTransientError_.isEmpty())
            message = this->standbyTransientError_;
        else if (this->standbyActionPending_)
            message = this->standbyActionCommand_ == QStringLiteral("enter_standby")
                          ? I18N("正在进入待机...")
                          : I18N("正在退出待机...");
        else if (transitioning)
            message = StandbyStateDisplayName(this->standbyState_);
        else if (this->standbyState_ == QStringLiteral("error"))
            message = this->standbyLastError_.isEmpty()
                          ? I18N("错误")
                          : this->standbyLastError_;
        this->standbyMessageLabel_->setText(message);
        this->standbyMessageLabel_->setVisible(!message.isEmpty());
    }
}

void beamedge::client::SettingsDialog::setApplyButtonText(const QString &text)
{
    if (this->applyButton_ != nullptr)
    {
        this->applyButton_->setText(text);
        this->applyButton_->setIcon(QIcon());
    }
}

void beamedge::client::SettingsDialog::setApplyPending()
{
    this->applying_ = true;
    this->dirtyWhileApplying_ = false;
    this->setApplyButtonText(I18N("应用中..."));
    if (this->applyButton_ != nullptr)
        this->applyButton_->setEnabled(false);
}

void beamedge::client::SettingsDialog::setApplySuccess()
{
    this->applying_ = false;
    if (this->dirtyWhileApplying_)
    {
        this->dirtyWhileApplying_ = false;
        this->setApplyButtonText(I18N("应用"));
    }
    else
    {
        this->setApplyButtonText(I18N("应用"));
        if (this->applyButton_ != nullptr)
        {
            this->applyButton_->setIcon(beamedge::client::makeSvgIcon(
                QStringLiteral(":/icons/action/apply.svg"), QColor(255, 255, 255), 16));
            this->applyButton_->setIconSize(QSize(16, 16));
        }
    }
    if (this->applyButton_ != nullptr)
        this->applyButton_->setEnabled(true);
}

void beamedge::client::SettingsDialog::setApplyFailure(const QString &message)
{
    this->applying_ = false;
    this->dirtyWhileApplying_ = false;
    this->setApplyButtonText(I18N("应用失败"));
    if (this->applyButton_ != nullptr)
        this->applyButton_->setEnabled(true);
    if (!message.isEmpty())
        this->setAlgorithmStatus(message);
}

void beamedge::client::SettingsDialog::markDirty()
{
    if (this->applying_)
    {
        this->dirtyWhileApplying_ = true;
        return;
    }
    if (this->applyButton_ != nullptr && this->applyButton_->text() != I18N("应用"))
        this->applyButton_->setText(I18N("应用"));
}
