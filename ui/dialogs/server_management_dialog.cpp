#include "ui/dialogs/server_management_dialog.h"

#include <algorithm>
#include <cmath>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include "core/file_hash.h"
#include "net/control_client.h"
#include "net/update_client.h"
#include "ui/i18n.h"

namespace
{
    QString FormatBytes(qint64 bytes)
    {
        if (bytes < 1024)
            return QStringLiteral("%1 B").arg(bytes);
        if (bytes < 1024 * 1024)
            return QStringLiteral("%1 KiB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1);
        return QStringLiteral("%1 MiB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 2);
    }

    QString ReadJsonNumberString(const QJsonValue &value)
    {
        if (value.isString())
            return value.toString();
        if (value.isDouble())
            return QString::number(static_cast<qint64>(value.toDouble()));
        return QString();
    }

    qint64 ReadJsonInteger(const QJsonValue &value, qint64 fallback)
    {
        if (value.isDouble())
            return static_cast<qint64>(value.toDouble());
        if (value.isString())
        {
            bool ok = false;
            const qint64 parsed = value.toString().toLongLong(&ok);
            return ok ? parsed : fallback;
        }
        return fallback;
    }

    double ReadJsonDouble(const QJsonValue &value, double fallback)
    {
        if (value.isDouble())
            return value.toDouble(fallback);
        if (value.isString())
        {
            bool ok = false;
            const double parsed = value.toString().toDouble(&ok);
            return ok ? parsed : fallback;
        }
        return fallback;
    }

    QString ControlErrorText(int error, const QString &info)
    {
        QString text;
        switch (error)
        {
        case 1:
            text = I18N("请求 JSON 无效");
            break;
        case 2:
            text = I18N("服务器不支持该命令");
            break;
        case 3:
            text = I18N("参数无效");
            break;
        case 4:
            text = I18N("服务器未就绪");
            break;
        case 5:
            text = I18N("服务器忙");
            break;
        case 6:
            text = I18N("服务器内部错误");
            break;
        case 7:
            text = I18N("升级令牌无效");
            break;
        case 8:
            text = I18N("服务器正在升级中，当前操作不可用");
            break;
        default:
            text = I18N("命令失败");
            break;
        }
        if (error != 0 && !info.isEmpty())
            text += QStringLiteral(": ") + info;
        return text;
    }
}

beamedge::client::ServerManagementDialog::ServerManagementDialog(
    ControlClient *client,
    const QString &host,
    quint16 controlPort,
    const QString &updateToken,
    const ServerLimits &limits,
    const QString &serverVersion,
    QWidget *parent)
    : QDialog(parent),
      client_(client),
      host_(host),
      controlPort_(controlPort),
      updateToken_(updateToken),
      limits_(limits),
      serverVersion_(serverVersion)
{
    this->setWindowTitle(I18N("服务器管理"));
    this->setMinimumWidth(660);
    this->setMinimumHeight(620);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    auto *token_row = new QHBoxLayout;
    token_row->setContentsMargins(0, 0, 0, 0);
    token_row->addWidget(new QLabel(I18N("升级令牌")));
    this->tokenEdit_ = new QLineEdit(this->updateToken_);
    this->tokenEdit_->setMinimumWidth(220);
    this->tokenEdit_->setToolTip(
        I18N("对应板端 configs/server_config.json 的 update-token; 可在设置中保存."));
    token_row->addWidget(this->tokenEdit_, 1);
    layout->addLayout(token_row);

    this->tabs_ = new QTabWidget;

    // ---------------------------------------------------------------- Server update
    auto *server_page = new QWidget;
    auto *server_layout = new QVBoxLayout(server_page);
    server_layout->setContentsMargins(10, 10, 10, 10);
    server_layout->setSpacing(8);
    auto *server_form = new QFormLayout;
    server_form->setContentsMargins(0, 0, 0, 0);
    server_form->setHorizontalSpacing(10);
    server_form->setVerticalSpacing(8);
    this->serverVersionLabel_ = new QLabel(this->serverVersion_.isEmpty() ? I18N("未知")
                                                                          : this->serverVersion_);
    this->connectionLabel_ = new QLabel(this->client_ != nullptr && this->client_->isConnected()
                                           ? I18N("已连接")
                                           : I18N("未连接"));
    server_form->addRow(I18N("服务器版本"), this->serverVersionLabel_);
    server_form->addRow(I18N("连接状态"), this->connectionLabel_);

    auto *package_row = new QHBoxLayout;
    package_row->setContentsMargins(0, 0, 0, 0);
    this->packagePathEdit_ = new QLineEdit;
    this->packagePathEdit_->setReadOnly(true);
    this->packagePathEdit_->setPlaceholderText(I18N("选择 BeamEdge-Server-<version>-aarch64.tar.gz"));
    auto *browse_package_button = new QPushButton(I18N("选择..."));
    package_row->addWidget(this->packagePathEdit_, 1);
    package_row->addWidget(browse_package_button);
    server_form->addRow(I18N("升级包"), package_row);

    this->packageShaLabel_ = new QLabel(I18N("未选择"));
    this->packageShaLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    this->packageShaLabel_->setWordWrap(true);
    server_form->addRow(I18N("SHA-256"), this->packageShaLabel_);

    this->updateProgress_ = new QProgressBar;
    this->updateProgress_->setRange(0, 100);
    this->updateProgress_->setValue(0);
    server_form->addRow(I18N("上传进度"), this->updateProgress_);

    this->updateStatusLabel_ = new QLabel(I18N("空闲"));
    this->updateStatusLabel_->setWordWrap(true);
    this->updateStatusLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    server_form->addRow(I18N("状态"), this->updateStatusLabel_);

    auto *server_buttons = new QHBoxLayout;
    server_buttons->setContentsMargins(0, 0, 0, 0);
    this->startUpdateButton_ = new QPushButton(I18N("开始升级"));
    this->cancelUpdateButton_ = new QPushButton(I18N("取消升级"));
    this->queryUpdateButton_ = new QPushButton(I18N("查询状态"));
    server_buttons->addWidget(this->startUpdateButton_);
    server_buttons->addWidget(this->cancelUpdateButton_);
    server_buttons->addWidget(this->queryUpdateButton_);
    server_buttons->addStretch(1);
    server_form->addRow(server_buttons);

    server_layout->addLayout(server_form);
    auto *server_note = new QLabel(I18N(
        "升级会先停止信号处理并释放硬件，升级包通过 8081 端口上传；"
        "服务器校验 SHA-256、版本和硬件配置后重启并只替换 server 与 version.json。"));
    server_note->setWordWrap(true);
    server_note->setProperty("role", "hint");
    server_layout->addWidget(server_note);
    server_layout->addStretch(1);
    tabs_->addTab(server_page, I18N("服务器升级"));

    // ---------------------------------------------------------------- Model update
    auto *model_page = new QWidget;
    auto *model_layout = new QVBoxLayout(model_page);
    model_layout->setContentsMargins(10, 10, 10, 10);
    model_layout->setSpacing(8);
    auto *model_form = new QFormLayout;
    model_form->setContentsMargins(0, 0, 0, 0);
    model_form->setHorizontalSpacing(10);
    model_form->setVerticalSpacing(8);
    auto *model_row = new QHBoxLayout;
    model_row->setContentsMargins(0, 0, 0, 0);
    this->modelPathEdit_ = new QLineEdit;
    this->modelPathEdit_->setReadOnly(true);
    this->modelPathEdit_->setPlaceholderText(I18N("选择 RKNN 模型文件 (.rknn)"));
    auto *browse_model_button = new QPushButton(I18N("选择..."));
    model_row->addWidget(this->modelPathEdit_, 1);
    model_row->addWidget(browse_model_button);
    model_form->addRow(I18N("模型文件"), model_row);
    this->modelShaLabel_ = new QLabel(I18N("未选择"));
    this->modelShaLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    this->modelShaLabel_->setWordWrap(true);
    model_form->addRow(I18N("SHA-256"), this->modelShaLabel_);

    this->modelProgress_ = new QProgressBar;
    this->modelProgress_->setRange(0, 100);
    this->modelProgress_->setValue(0);
    model_form->addRow(I18N("上传进度"), this->modelProgress_);

    this->modelStatusLabel_ = new QLabel(I18N("空闲"));
    this->modelStatusLabel_->setWordWrap(true);
    this->modelStatusLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    model_form->addRow(I18N("状态"), this->modelStatusLabel_);

    auto *model_buttons = new QHBoxLayout;
    model_buttons->setContentsMargins(0, 0, 0, 0);
    this->startModelButton_ = new QPushButton(I18N("开始更新"));
    this->cancelModelButton_ = new QPushButton(I18N("取消"));
    model_buttons->addWidget(this->startModelButton_);
    model_buttons->addWidget(this->cancelModelButton_);
    model_buttons->addStretch(1);
    model_form->addRow(model_buttons);
    model_layout->addLayout(model_form);

    auto *model_note = new QLabel(I18N(
        "模型通过控制端口 8080 的 MODEL_DATA 帧上传，完成后服务器校验大小和 SHA-256；"
        "新模型在服务器重启后生效。"));
    model_note->setWordWrap(true);
    model_note->setProperty("role", "hint");
    model_layout->addWidget(model_note);
    model_layout->addStretch(1);
    tabs_->addTab(model_page, I18N("模型更新"));

    // ---------------------------------------------------------------- Device config
    auto *config_page = new QWidget;
    auto *config_layout = new QVBoxLayout(config_page);
    config_layout->setContentsMargins(10, 10, 10, 10);
    config_layout->setSpacing(8);
    auto *config_form = new QFormLayout;
    config_form->setContentsMargins(0, 0, 0, 0);
    config_form->setHorizontalSpacing(10);
    config_form->setVerticalSpacing(8);

    this->arrayEdit_ = new QPlainTextEdit;
    this->arrayEdit_->setMinimumHeight(220);
    this->arrayEdit_->setPlaceholderText(I18N("点击 读取阵列配置 获取板端 configs/array_config.json"));
    config_form->addRow(I18N("阵列配置 JSON"), this->arrayEdit_);

    auto *array_buttons = new QHBoxLayout;
    array_buttons->setContentsMargins(0, 0, 0, 0);
    this->readArrayButton_ = new QPushButton(I18N("读取阵列配置"));
    this->applyArrayButton_ = new QPushButton(I18N("应用阵列配置"));
    array_buttons->addWidget(this->readArrayButton_);
    array_buttons->addWidget(this->applyArrayButton_);
    array_buttons->addStretch(1);
    config_form->addRow(array_buttons);
    this->arrayStatusLabel_ = new QLabel(I18N("阵列配置修改后需重启服务器生效"));
    this->arrayStatusLabel_->setWordWrap(true);
    this->arrayStatusLabel_->setProperty("role", "hint");
    config_form->addRow(I18N("阵列状态"), this->arrayStatusLabel_);

    auto *taper_row = new QHBoxLayout;
    taper_row->setContentsMargins(0, 0, 0, 0);
    this->scanTaperCombo_ = new QComboBox;
    this->scanTaperCombo_->addItem(I18N("无 (均匀)"), QStringLiteral("none"));
    this->scanTaperCombo_->addItem(QStringLiteral("Chebyshev"), QStringLiteral("chebyshev"));
    this->scanTaperSidelobeSpin_ = new QDoubleSpinBox;
    this->scanTaperSidelobeSpin_->setRange(10.0, 80.0);
    this->scanTaperSidelobeSpin_->setDecimals(1);
    this->scanTaperSidelobeSpin_->setSingleStep(1.0);
    this->scanTaperSidelobeSpin_->setValue(30.0);
    this->scanTaperSidelobeSpin_->setSuffix(QStringLiteral(" dB"));
    this->applyTaperButton_ = new QPushButton(I18N("应用扫描加权"));
    taper_row->addWidget(this->scanTaperCombo_);
    taper_row->addWidget(new QLabel(I18N("旁瓣衰减")));
    taper_row->addWidget(this->scanTaperSidelobeSpin_);
    taper_row->addWidget(this->applyTaperButton_);
    taper_row->addStretch(1);
    config_form->addRow(I18N("扫描加权"), taper_row);
    this->taperStatusLabel_ = new QLabel(I18N(
        "Chebyshev 加权仅作用于 CBF 扫描, MVDR-DL 保持自适应; 修改后重启服务器生效."));
    this->taperStatusLabel_->setWordWrap(true);
    this->taperStatusLabel_->setProperty("role", "hint");
    config_form->addRow(I18N("扫描加权状态"), this->taperStatusLabel_);

    auto *fir_row = new QHBoxLayout;
    fir_row->setContentsMargins(0, 0, 0, 0);
    this->firCombo_ = new QComboBox;
    this->applyFirButton_ = new QPushButton(I18N("应用 FIR 长度"));
    fir_row->addWidget(this->firCombo_);
    fir_row->addWidget(this->applyFirButton_);
    fir_row->addStretch(1);
    config_form->addRow(I18N("FIR 长度"), fir_row);
    this->firStatusLabel_ = new QLabel(I18N("FIR 长度修改后需重启服务器生效"));
    this->firStatusLabel_->setWordWrap(true);
    this->firStatusLabel_->setProperty("role", "hint");
    config_form->addRow(I18N("FIR 状态"), this->firStatusLabel_);

    config_layout->addLayout(config_form);
    auto *config_note = new QLabel(I18N(
        "阵列、扫描加权和 FIR 配置会持久化到板端 configs/；只保存配置，不会重启波束形成器，重启服务器后生效。"));
    config_note->setWordWrap(true);
    config_note->setProperty("role", "hint");
    config_layout->addWidget(config_note);
    config_layout->addStretch(1);
    tabs_->addTab(config_page, I18N("设备配置"));
    layout->addWidget(this->tabs_, 1);

    // FIR length choices from server limits.
    int fir_min = std::max(1, this->limits_.firMinLength);
    int fir_max = std::max(fir_min, this->limits_.firMaxLength);
    for (int value = 1; value <= fir_max && value > 0; value <<= 1)
    {
        if (value >= fir_min)
            this->firCombo_->addItem(QString::number(value), value);
    }
    if (this->limits_.firLength > 0 && this->firCombo_->findData(this->limits_.firLength) < 0)
        this->firCombo_->addItem(QString::number(this->limits_.firLength), this->limits_.firLength);
    const int current_fir_index = this->firCombo_->findData(this->limits_.firLength);
    if (current_fir_index >= 0)
        this->firCombo_->setCurrentIndex(current_fir_index);

    this->logEdit_ = new QPlainTextEdit;
    this->logEdit_->setReadOnly(true);
    this->logEdit_->setMaximumBlockCount(500);
    this->logEdit_->setMinimumHeight(110);
    layout->addWidget(this->logEdit_);

    auto *buttons = new QDialogButtonBox;
    QPushButton *close_button = buttons->addButton(I18N("关闭"), QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);
    connect(close_button, &QPushButton::clicked, this, &QDialog::reject);

    connect(browse_package_button, &QPushButton::clicked, this, &ServerManagementDialog::onBrowsePackage);
    connect(browse_model_button, &QPushButton::clicked, this, &ServerManagementDialog::onBrowseModel);
    connect(this->startUpdateButton_, &QPushButton::clicked, this, &ServerManagementDialog::onStartServerUpdate);
    connect(this->cancelUpdateButton_, &QPushButton::clicked, this, &ServerManagementDialog::onCancelServerUpdate);
    connect(this->queryUpdateButton_, &QPushButton::clicked, this, &ServerManagementDialog::onQueryUpdateStatus);
    connect(this->startModelButton_, &QPushButton::clicked, this, &ServerManagementDialog::onStartModelUpdate);
    connect(this->cancelModelButton_, &QPushButton::clicked, this, &ServerManagementDialog::onCancelModelUpdate);
    connect(this->readArrayButton_, &QPushButton::clicked, this, &ServerManagementDialog::onReadArrayConfig);
    connect(this->applyArrayButton_, &QPushButton::clicked, this, &ServerManagementDialog::onApplyArrayConfig);
    connect(this->applyTaperButton_, &QPushButton::clicked, this, &ServerManagementDialog::onApplyScanTaper);
    connect(this->scanTaperCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int)
            { this->updateTaperControls(); });
    connect(this->applyFirButton_, &QPushButton::clicked, this, &ServerManagementDialog::onApplyFirConfig);

    this->pollTimer_ = new QTimer(this);
    this->pollTimer_->setInterval(2000);
    connect(this->pollTimer_, &QTimer::timeout, this, &ServerManagementDialog::onUpdatePollTimer);

    this->modelTimer_ = new QTimer(this);
    this->modelTimer_->setSingleShot(false);
    connect(this->modelTimer_, &QTimer::timeout, this, &ServerManagementDialog::onModelTimer);

    this->updateClient_ = new UpdateClient(this);
    connect(this->updateClient_, &UpdateClient::progress, this, &ServerManagementDialog::onUpdateProgress);
    connect(this->updateClient_, &UpdateClient::finished, this, &ServerManagementDialog::onUpdateFinished);
    connect(this->updateClient_, &UpdateClient::logMessage, this, &ServerManagementDialog::appendLog);

    if (this->client_ != nullptr)
    {
        connect(this->client_, &ControlClient::commandFinished,
                this, &ServerManagementDialog::onCommandFinished, Qt::QueuedConnection);
        connect(this->client_, &ControlClient::connectionChanged,
                this, &ServerManagementDialog::onConnectionChanged, Qt::QueuedConnection);
    }

    this->updateControls();
    if (this->client_ != nullptr && this->client_->isConnected())
    {
        QTimer::singleShot(0, this, [this]()
                           {
                               if (this->client_ != nullptr && this->client_->isConnected())
                                   this->sendCommand(QStringLiteral("update_status"));
                           });
    }
}

beamedge::client::ServerManagementDialog::~ServerManagementDialog()
{
    if (this->updateClient_ != nullptr)
        this->updateClient_->cancel();
    if (this->modelFile_.isOpen())
        this->modelFile_.close();
}

void beamedge::client::ServerManagementDialog::appendLog(const QString &text)
{
    if (text.trimmed().isEmpty())
        return;
    const QString line = QStringLiteral("[%1] %2")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")),
                                  text);
    if (this->logEdit_ != nullptr)
        this->logEdit_->appendPlainText(line);
    emit this->logMessage(line);
}

QString beamedge::client::ServerManagementDialog::tokenText() const
{
    return this->tokenEdit_ != nullptr ? this->tokenEdit_->text().trimmed() : QString();
}

void beamedge::client::ServerManagementDialog::sendCommand(const QString &cmd, const QJsonObject &params)
{
    if (this->client_ == nullptr)
        return;
    this->client_->sendCommand(cmd, params);
}

void beamedge::client::ServerManagementDialog::updateServerStatusLabel()
{
    if (this->serverVersionLabel_ != nullptr)
    {
        QString version = this->serverVersion_.isEmpty() ? I18N("未知") : this->serverVersion_;
        if (!this->lastUpdateState_.isEmpty())
            version += QStringLiteral(" (") + this->lastUpdateState_ + QStringLiteral(")");
        this->serverVersionLabel_->setText(version);
    }
    if (this->connectionLabel_ != nullptr)
    {
        this->connectionLabel_->setText(this->client_ != nullptr && this->client_->isConnected()
                                            ? I18N("已连接")
                                            : I18N("未连接"));
    }
}

void beamedge::client::ServerManagementDialog::updateControls()
{
    const bool connected = this->client_ != nullptr && this->client_->isConnected();
    const bool server_busy = this->serverStage_ != ServerStage::Idle;
    const bool any_busy = server_busy || this->modelBusy_;

    if (this->tokenEdit_ != nullptr)
        this->tokenEdit_->setEnabled(!any_busy);
    if (this->startUpdateButton_ != nullptr)
    {
        this->startUpdateButton_->setEnabled(connected && !server_busy && !this->modelBusy_ &&
                                             !this->packagePath_.isEmpty());
    }
    if (this->cancelUpdateButton_ != nullptr)
    {
        const bool can_cancel =
            this->serverStage_ == ServerStage::Uploading ||
            (this->serverStage_ == ServerStage::Idle &&
             (this->lastUpdateState_ == QStringLiteral("prepared") ||
              this->lastUpdateState_ == QStringLiteral("receiving")));
        this->cancelUpdateButton_->setEnabled(connected && can_cancel);
    }
    if (this->queryUpdateButton_ != nullptr)
        this->queryUpdateButton_->setEnabled(connected);
    if (this->startModelButton_ != nullptr)
    {
        this->startModelButton_->setEnabled(connected && !this->modelBusy_ && !server_busy &&
                                            !this->modelPath_.isEmpty());
    }
    if (this->cancelModelButton_ != nullptr)
    {
        this->cancelModelButton_->setEnabled(connected && this->modelBusy_ &&
                                             !this->modelWaitingEnd_ && !this->modelAbortPending_);
    }
    if (this->tabs_ != nullptr)
    {
        this->tabs_->setTabEnabled(1, !server_busy);
        this->tabs_->setTabEnabled(2, !server_busy && !this->modelBusy_);
    }
    const bool config_enabled = connected && !any_busy;
    if (this->readArrayButton_ != nullptr)
        this->readArrayButton_->setEnabled(config_enabled);
    if (this->applyArrayButton_ != nullptr)
        this->applyArrayButton_->setEnabled(config_enabled);
    if (this->applyFirButton_ != nullptr)
        this->applyFirButton_->setEnabled(config_enabled);
    if (this->scanTaperCombo_ != nullptr)
        this->scanTaperCombo_->setEnabled(config_enabled);
    if (this->applyTaperButton_ != nullptr)
        this->applyTaperButton_->setEnabled(config_enabled);
    this->updateTaperControls();
    this->updateServerStatusLabel();
}

void beamedge::client::ServerManagementDialog::updateTaperControls()
{
    if (this->scanTaperSidelobeSpin_ == nullptr)
        return;
    const bool connected = this->client_ != nullptr && this->client_->isConnected();
    const bool any_busy = this->serverStage_ != ServerStage::Idle || this->modelBusy_;
    const bool chebyshev = this->scanTaperCombo_ != nullptr &&
                           this->scanTaperCombo_->currentData().toString() ==
                               QStringLiteral("chebyshev");
    this->scanTaperSidelobeSpin_->setEnabled(connected && !any_busy && chebyshev);
}

void beamedge::client::ServerManagementDialog::loadTaperControls(const QJsonObject &arrayConfig)
{
    const QJsonObject info = arrayConfig.value(QStringLiteral("beam_forming_array"))
                                 .toObject()
                                 .value(QStringLiteral("info"))
                                 .toObject();
    QString type = info.value(QStringLiteral("scan-taper-type")).toString().trimmed().toLower();
    if (type != QStringLiteral("chebyshev") && type != QStringLiteral("none"))
        type = QStringLiteral("none");
    double sidelobe = ReadJsonDouble(
        info.value(QStringLiteral("scan-taper-sidelobe-level-db")), 30.0);
    if (!std::isfinite(sidelobe))
        sidelobe = 30.0;
    sidelobe = std::max(10.0, std::min(80.0, sidelobe));
    if (this->scanTaperCombo_ != nullptr)
    {
        const QSignalBlocker blocker(this->scanTaperCombo_);
        const int index = this->scanTaperCombo_->findData(type);
        this->scanTaperCombo_->setCurrentIndex(index >= 0 ? index : 0);
    }
    if (this->scanTaperSidelobeSpin_ != nullptr)
    {
        const QSignalBlocker blocker(this->scanTaperSidelobeSpin_);
        this->scanTaperSidelobeSpin_->setValue(sidelobe);
    }
    this->updateTaperControls();
}

void beamedge::client::ServerManagementDialog::onConnectionChanged(bool connected, const QString &detail)
{
    if (this->connectionLabel_ != nullptr)
        this->connectionLabel_->setText(connected ? I18N("已连接") : I18N("未连接"));
    this->appendLog(connected ? QStringLiteral("Control connection restored")
                              : QStringLiteral("Control connection lost: ") + detail);
    if (this->serverStage_ == ServerStage::Applying)
    {
        if (this->updateStatusLabel_ != nullptr)
        {
            this->updateStatusLabel_->setText(
                connected ? I18N("服务器已重连，查询升级状态...")
                          : I18N("等待服务器重启并重新连接..."));
        }
        if (connected && this->client_ != nullptr)
            this->sendCommand(QStringLiteral("update_status"));
    }
    this->updateControls();
}

void beamedge::client::ServerManagementDialog::onBrowsePackage()
{
    const QString path = QFileDialog::getOpenFileName(
        this, I18N("选择服务器升级包"), QString(),
        I18N("BeamEdge Server 升级包 (*.tar.gz);;所有文件 (*)"));
    if (path.isEmpty())
        return;
    QString sha;
    qint64 size = 0;
    QString error;
    if (!computeFileSha256(path, &sha, &size, &error))
    {
        QMessageBox::warning(this, I18N("服务器升级"), error);
        return;
    }
    this->packagePath_ = path;
    this->packageSha256_ = sha;
    this->packageSize_ = size;
    this->packagePathEdit_->setText(QFileInfo(path).fileName());
    this->packagePathEdit_->setToolTip(path);
    this->packageShaLabel_->setText(sha + QStringLiteral("  (") + FormatBytes(size) + QStringLiteral(")"));
    this->appendLog(QStringLiteral("Selected package: %1 (%2), sha256=%3")
                        .arg(path, FormatBytes(size), sha));
    this->updateControls();
}

void beamedge::client::ServerManagementDialog::onBrowseModel()
{
    const QString path = QFileDialog::getOpenFileName(
        this, I18N("选择 RKNN 模型"), QString(),
        I18N("RKNN 模型 (*.rknn);;所有文件 (*)"));
    if (path.isEmpty())
        return;
    QString sha;
    qint64 size = 0;
    QString error;
    if (!computeFileSha256(path, &sha, &size, &error))
    {
        QMessageBox::warning(this, I18N("模型更新"), error);
        return;
    }
    this->modelPath_ = path;
    this->modelSha256_ = sha;
    this->modelTotalBytes_ = size;
    this->modelPathEdit_->setText(QFileInfo(path).fileName());
    this->modelPathEdit_->setToolTip(path);
    this->modelShaLabel_->setText(sha + QStringLiteral("  (") + FormatBytes(size) + QStringLiteral(")"));
    this->appendLog(QStringLiteral("Selected model: %1 (%2), sha256=%3")
                        .arg(path, FormatBytes(size), sha));
    this->updateControls();
}

void beamedge::client::ServerManagementDialog::setUpdateProgress(qint64 sent, qint64 total)
{
    int percent = 0;
    if (total > 0)
        percent = static_cast<int>(std::min<qint64>(100, (sent * 100) / total));
    this->updateProgress_->setValue(percent);
    if (this->updateStatusLabel_ != nullptr && total > 0)
    {
        this->updateStatusLabel_->setText(
            I18N("正在上传升级包: %1 / %2 (%3%)")
                .arg(FormatBytes(sent), FormatBytes(total))
                .arg(percent));
    }
}

void beamedge::client::ServerManagementDialog::onStartServerUpdate()
{
    if (this->serverStage_ != ServerStage::Idle)
        return;
    if (this->client_ == nullptr || !this->client_->isConnected())
    {
        this->updateStatusLabel_->setText(I18N("未连接服务器"));
        return;
    }
    const QString token = this->tokenText();
    if (token.isEmpty())
    {
        this->updateStatusLabel_->setText(I18N("升级令牌不能为空"));
        return;
    }
    if (this->packagePath_.isEmpty() || this->packageSha256_.size() != 64)
    {
        this->updateStatusLabel_->setText(I18N("请先选择有效的升级包"));
        return;
    }
    if (this->packageSize_ <= 0 || this->packageSize_ > 64LL * 1024 * 1024)
    {
        this->updateStatusLabel_->setText(I18N("升级包大小必须在 1 字节到 64 MiB 之间"));
        return;
    }
    this->activeToken_ = token;
    this->serverErrorMessage_.clear();
    this->serverStage_ = ServerStage::Preparing;
    this->updateProgress_->setValue(0);
    this->updateStatusLabel_->setText(I18N("正在准备服务器升级..."));
    this->appendLog(QStringLiteral("Sending update_prepare"));
    this->updateControls();
    QJsonObject params;
    params["token"] = token;
    this->sendCommand(QStringLiteral("update_prepare"), params);
}

void beamedge::client::ServerManagementDialog::startServerUpload(const QJsonObject &params)
{
    const int port = static_cast<int>(ReadJsonInteger(params.value(QStringLiteral("update_port")), 8081));
    if (port <= 0 || port > 65535)
    {
        this->finishServerUpdate(false, I18N("服务器返回的升级端口无效"));
        return;
    }
    const QString current = params.value(QStringLiteral("current_version")).toString();
    if (!current.isEmpty())
        this->serverVersion_ = current;
    qint64 chunk = ReadJsonInteger(params.value(QStringLiteral("max_chunk_bytes")), 1024 * 1024);
    if (chunk <= 0)
        chunk = 1024 * 1024;
    chunk = std::min<qint64>(chunk, 8 * 1024 * 1024);
    this->appendLog(QStringLiteral("update_prepare ok: update_port=%1, chunk=%2")
                        .arg(port)
                        .arg(chunk));
    this->serverStage_ = ServerStage::Uploading;
    this->updateProgress_->setValue(0);
    this->updateStatusLabel_->setText(I18N("正在连接升级端口并上传..."));
    this->updateControls();
    this->updateClient_->start(this->host_,
                               static_cast<quint16>(port),
                               this->activeToken_,
                               this->packagePath_,
                               this->packageSha256_,
                               static_cast<int>(chunk),
                               30000);
}

void beamedge::client::ServerManagementDialog::onUpdateProgress(qint64 sentBytes, qint64 totalBytes)
{
    if (this->serverStage_ == ServerStage::Uploading)
        this->setUpdateProgress(sentBytes, totalBytes);
}

void beamedge::client::ServerManagementDialog::onUpdateFinished(bool ok,
                                                                const QString &state,
                                                                const QString &info,
                                                                const QString &error)
{
    if (ok)
    {
        this->serverErrorMessage_.clear();
        this->serverStage_ = ServerStage::Applying;
        this->updateProgress_->setValue(100);
        this->updateStatusLabel_->setText(I18N("升级包校验通过，服务器正在应用并重启..."));
        this->appendLog(QStringLiteral("Upload finished, server state=%1 %2").arg(state, info));
        this->updateControls();
        this->pollTimer_->start();
        this->sendCommand(QStringLiteral("update_status"));
        return;
    }

    if (error == QStringLiteral("cancelled"))
    {
        this->appendLog(QStringLiteral("Upload cancelled, sending update_cancel"));
        this->serverStage_ = ServerStage::Cancelling;
        this->updateStatusLabel_->setText(I18N("正在取消服务器升级..."));
        this->updateControls();
        QJsonObject params;
        params["token"] = this->activeToken_;
        this->sendCommand(QStringLiteral("update_cancel"), params);
        return;
    }

    const QString message = info.isEmpty() ? error : info;
    this->serverErrorMessage_ = message;
    this->appendLog(QStringLiteral("Upload failed: %1 (%2)").arg(message, error));
    this->updateStatusLabel_->setText(I18N("升级失败: ") + message);
    this->serverStage_ = ServerStage::Cancelling;
    this->updateControls();
    QJsonObject params;
    params["token"] = this->activeToken_;
    this->sendCommand(QStringLiteral("update_cancel"), params);
}

void beamedge::client::ServerManagementDialog::finishServerUpdate(bool ok, const QString &message)
{
    this->pollTimer_->stop();
    this->serverStage_ = ServerStage::Idle;
    if (ok)
    {
        this->updateProgress_->setValue(100);
        if (this->updateStatusLabel_ != nullptr)
            this->updateStatusLabel_->setText(message);
        this->appendLog(QStringLiteral("Server update finished: ") + message);
    }
    else
    {
        if (this->updateStatusLabel_ != nullptr)
            this->updateStatusLabel_->setText(message);
        this->appendLog(QStringLiteral("Server update error: ") + message);
    }
    this->updateControls();
}

void beamedge::client::ServerManagementDialog::onCancelServerUpdate()
{
    if (this->client_ == nullptr || !this->client_->isConnected())
        return;
    if (this->serverStage_ == ServerStage::Uploading)
    {
        this->updateStatusLabel_->setText(I18N("正在取消服务器升级..."));
        this->updateClient_->cancel();
        return;
    }
    if (this->serverStage_ == ServerStage::Idle &&
        (this->lastUpdateState_ == QStringLiteral("prepared") ||
         this->lastUpdateState_ == QStringLiteral("receiving")))
    {
        const QString token = this->tokenText();
        if (token.isEmpty())
        {
            this->updateStatusLabel_->setText(I18N("升级令牌不能为空"));
            return;
        }
        this->activeToken_ = token;
        this->serverErrorMessage_.clear();
        this->serverStage_ = ServerStage::Cancelling;
        this->updateStatusLabel_->setText(I18N("正在取消服务器升级..."));
        this->updateControls();
        QJsonObject params;
        params["token"] = token;
        this->appendLog(QStringLiteral("Sending update_cancel"));
        this->sendCommand(QStringLiteral("update_cancel"), params);
    }
}

void beamedge::client::ServerManagementDialog::onQueryUpdateStatus()
{
    if (this->client_ == nullptr || !this->client_->isConnected())
        return;
    this->sendCommand(QStringLiteral("update_status"));
}

void beamedge::client::ServerManagementDialog::onUpdatePollTimer()
{
    if (this->serverStage_ != ServerStage::Applying)
    {
        this->pollTimer_->stop();
        return;
    }
    if (this->client_ != nullptr && this->client_->isConnected())
    {
        this->sendCommand(QStringLiteral("update_status"));
    }
    else if (this->updateStatusLabel_ != nullptr)
    {
        this->updateStatusLabel_->setText(I18N("等待服务器重启并重新连接..."));
    }
}

void beamedge::client::ServerManagementDialog::onStartModelUpdate()
{
    if (this->modelBusy_)
        return;
    if (this->client_ == nullptr || !this->client_->isConnected())
    {
        this->modelStatusLabel_->setText(I18N("未连接服务器"));
        return;
    }
    const QString token = this->tokenText();
    if (token.isEmpty())
    {
        this->modelStatusLabel_->setText(I18N("升级令牌不能为空"));
        return;
    }
    if (this->modelPath_.isEmpty() || this->modelSha256_.size() != 64)
    {
        this->modelStatusLabel_->setText(I18N("请先选择有效的模型文件"));
        return;
    }
    if (this->modelTotalBytes_ <= 0 || this->modelTotalBytes_ > 256LL * 1024 * 1024)
    {
        this->modelStatusLabel_->setText(I18N("模型文件大小必须在 1 字节到 256 MiB 之间"));
        return;
    }
    this->modelToken_ = token;
    this->modelSentBytes_ = 0;
    this->modelBusy_ = true;
    this->modelUploading_ = false;
    this->modelWaitingEnd_ = false;
    this->modelAbortPending_ = false;
    this->modelProgress_->setValue(0);
    this->modelStatusLabel_->setText(I18N("正在请求开始模型更新..."));
    this->appendLog(QStringLiteral("Sending model_update_begin (%1 bytes, sha256=%2)")
                        .arg(this->modelTotalBytes_)
                        .arg(this->modelSha256_));
    this->updateControls();
    QJsonObject params;
    params["token"] = token;
    params["size"] = QString::number(this->modelTotalBytes_);
    params["sha256"] = this->modelSha256_;
    this->sendCommand(QStringLiteral("model_update_begin"), params);
}

void beamedge::client::ServerManagementDialog::failModelUpload(const QString &message)
{
    this->modelTimer_->stop();
    this->modelUploading_ = false;
    this->modelWaitingEnd_ = false;
    this->modelAbortPending_ = false;
    this->modelBusy_ = false;
    if (this->modelFile_.isOpen())
        this->modelFile_.close();
    if (this->modelStatusLabel_ != nullptr)
        this->modelStatusLabel_->setText(message);
    this->appendLog(QStringLiteral("Model update failed: ") + message);
    this->updateControls();
}

void beamedge::client::ServerManagementDialog::onModelTimer()
{
    if (!this->modelUploading_)
    {
        this->modelTimer_->stop();
        return;
    }
    if (this->client_ == nullptr)
    {
        this->failModelUpload(I18N("控制连接不存在"));
        return;
    }
    const qint64 high_water = 4LL * 1024 * 1024;
    while (this->modelSentBytes_ < this->modelTotalBytes_ &&
           this->client_->pendingWriteBytes() < high_water)
    {
        const qint64 remaining = this->modelTotalBytes_ - this->modelSentBytes_;
        const qint64 chunk_size = std::min<qint64>(256 * 1024, remaining);
        const QByteArray chunk = this->modelFile_.read(chunk_size);
        if (chunk.size() != chunk_size)
        {
            const QString error = I18N("读取模型文件失败");
            this->modelTimer_->stop();
            this->modelUploading_ = false;
            QJsonObject abort_params;
            abort_params["token"] = this->modelToken_;
            this->sendCommand(QStringLiteral("model_update_abort"), abort_params);
            this->failModelUpload(error);
            return;
        }
        this->client_->sendModelData(chunk);
        this->modelSentBytes_ += chunk.size();
        const int percent = static_cast<int>((this->modelSentBytes_ * 100) / this->modelTotalBytes_);
        this->modelProgress_->setValue(percent);
    }
    if (this->modelSentBytes_ >= this->modelTotalBytes_)
    {
        this->modelTimer_->stop();
        this->modelUploading_ = false;
        this->modelWaitingEnd_ = true;
        this->modelStatusLabel_->setText(I18N("模型数据已发送，等待服务器校验..."));
        this->appendLog(QStringLiteral("Model data queued; sending model_update_end"));
        this->updateControls();
        QJsonObject params;
        params["token"] = this->modelToken_;
        this->sendCommand(QStringLiteral("model_update_end"), params);
        return;
    }
    this->modelTimer_->start(10);
}

void beamedge::client::ServerManagementDialog::onCancelModelUpdate()
{
    if (!this->modelBusy_ || this->modelAbortPending_)
        return;
    if (this->client_ == nullptr || !this->client_->isConnected())
        return;
    this->modelTimer_->stop();
    this->modelUploading_ = false;
    this->modelWaitingEnd_ = false;
    this->modelAbortPending_ = true;
    if (this->modelFile_.isOpen())
        this->modelFile_.close();
    this->modelStatusLabel_->setText(I18N("正在取消模型更新..."));
    this->appendLog(QStringLiteral("Sending model_update_abort"));
    this->updateControls();
    QJsonObject params;
    params["token"] = this->modelToken_;
    this->sendCommand(QStringLiteral("model_update_abort"), params);
}

void beamedge::client::ServerManagementDialog::onReadArrayConfig()
{
    if (this->client_ == nullptr || !this->client_->isConnected())
        return;
    this->arrayStatusLabel_->setText(I18N("正在读取阵列配置..."));
    this->sendCommand(QStringLiteral("get_array_config"));
}

void beamedge::client::ServerManagementDialog::onApplyArrayConfig()
{
    if (this->client_ == nullptr || !this->client_->isConnected())
        return;
    const QString text = this->arrayEdit_->toPlainText();
    QJsonParseError parse_error;
    const QJsonDocument document = QJsonDocument::fromJson(text.toUtf8(), &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !document.isObject())
    {
        this->arrayStatusLabel_->setText(
            I18N("阵列配置 JSON 无效: ") + parse_error.errorString());
        return;
    }
    this->pendingTaperApply_ = false;
    this->arrayStatusLabel_->setText(I18N("正在应用阵列配置..."));
    QJsonObject params;
    params["array_config"] = document.object();
    this->appendLog(QStringLiteral("Sending set_array_config"));
    this->sendCommand(QStringLiteral("set_array_config"), params);
}

void beamedge::client::ServerManagementDialog::onApplyScanTaper()
{
    if (this->client_ == nullptr || !this->client_->isConnected())
        return;
    const QString text = this->arrayEdit_->toPlainText().trimmed();
    if (text.isEmpty())
    {
        this->taperStatusLabel_->setText(I18N("请先读取阵列配置"));
        return;
    }
    QJsonParseError parse_error;
    const QJsonDocument document = QJsonDocument::fromJson(text.toUtf8(), &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !document.isObject())
    {
        this->taperStatusLabel_->setText(
            I18N("阵列配置 JSON 无效: ") + parse_error.errorString());
        return;
    }
    QJsonObject root = document.object();
    QJsonObject array = root.value(QStringLiteral("beam_forming_array")).toObject();
    if (array.isEmpty())
    {
        this->taperStatusLabel_->setText(I18N("阵列配置缺少 beam_forming_array"));
        return;
    }
    QJsonObject info = array.value(QStringLiteral("info")).toObject();
    info["scan-taper-type"] = this->scanTaperCombo_->currentData().toString();
    info["scan-taper-sidelobe-level-db"] =
        QString::number(this->scanTaperSidelobeSpin_->value(), 'f', 1);
    array["info"] = info;
    root["beam_forming_array"] = array;
    this->arrayEdit_->setPlainText(
        QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented)));
    this->pendingTaperApply_ = true;
    this->taperStatusLabel_->setText(I18N("正在应用扫描加权..."));
    this->arrayStatusLabel_->setText(I18N("正在应用扫描加权..."));
    QJsonObject params;
    params["array_config"] = root;
    this->appendLog(QStringLiteral("Sending set_array_config (scan taper type=%1, sidelobe=%2 dB)")
                        .arg(info.value(QStringLiteral("scan-taper-type")).toString())
                        .arg(info.value(QStringLiteral("scan-taper-sidelobe-level-db")).toString()));
    this->sendCommand(QStringLiteral("set_array_config"), params);
}

void beamedge::client::ServerManagementDialog::onApplyFirConfig()
{
    if (this->client_ == nullptr || !this->client_->isConnected())
        return;
    const int length = this->firCombo_->currentData().toInt();
    if (length <= 0)
    {
        this->firStatusLabel_->setText(I18N("无效的 FIR 长度"));
        return;
    }
    this->firStatusLabel_->setText(I18N("正在应用 FIR 长度..."));
    QJsonObject params;
    params["length"] = QString::number(length);
    this->appendLog(QStringLiteral("Sending set_fir_config length=%1").arg(length));
    this->sendCommand(QStringLiteral("set_fir_config"), params);
}

void beamedge::client::ServerManagementDialog::onCommandFinished(quint32 requestId,
                                                                 const QString &cmd,
                                                                 bool ok,
                                                                 int error,
                                                                 const QString &info,
                                                                 const QJsonObject &params)
{
    Q_UNUSED(requestId);
    const QString detail = ok ? info : ControlErrorText(error, info);

    if (cmd == QStringLiteral("update_prepare"))
    {
        if (this->serverStage_ != ServerStage::Preparing)
            return;
        if (!ok)
        {
            this->serverStage_ = ServerStage::Idle;
            this->updateStatusLabel_->setText(
                I18N("准备升级失败: ") + ControlErrorText(error, info));
            this->appendLog(QStringLiteral("update_prepare failed: error=%1 %2").arg(error).arg(info));
            this->updateControls();
            return;
        }
        this->appendLog(QStringLiteral("update_prepare ok"));
        this->startServerUpload(params);
        return;
    }

    if (cmd == QStringLiteral("update_cancel"))
    {
        if (this->serverStage_ != ServerStage::Cancelling)
            return;
        this->serverStage_ = ServerStage::Idle;
        if (ok)
        {
            this->lastUpdateState_ = QStringLiteral("idle");
            if (!this->serverErrorMessage_.isEmpty())
            {
                this->updateStatusLabel_->setText(I18N("升级失败: ") + this->serverErrorMessage_);
                this->serverErrorMessage_.clear();
            }
            else
            {
                this->updateStatusLabel_->setText(I18N("服务器升级已取消"));
            }
            this->appendLog(QStringLiteral("update_cancel ok"));
        }
        else
        {
            const QString msg = ControlErrorText(error, info);
            this->updateStatusLabel_->setText(I18N("取消升级失败: ") + msg);
            this->appendLog(QStringLiteral("update_cancel failed: ") + msg);
        }
        this->updateControls();
        return;
    }

    if (cmd == QStringLiteral("update_status"))
    {
        if (!ok)
        {
            if (this->serverStage_ == ServerStage::Applying)
                this->appendLog(QStringLiteral("update_status unavailable (server restarting): ") + detail);
            return;
        }
        const QString state = params.value(QStringLiteral("state")).toString();
        const QString from = params.value(QStringLiteral("from_version")).toString();
        const QString to = params.value(QStringLiteral("to_version")).toString();
        const QString message = params.value(QStringLiteral("message")).toString();
        const QString current = params.value(QStringLiteral("current_version")).toString();
        if (!current.isEmpty())
            this->serverVersion_ = current;
        if (!state.isEmpty())
            this->lastUpdateState_ = state;
        this->appendLog(QStringLiteral("update_status: state=%1 from=%2 to=%3 current=%4 %5")
                            .arg(state, from, to, current, message));

        if (this->serverStage_ == ServerStage::Applying)
        {
            if (state == QStringLiteral("success"))
            {
                this->finishServerUpdate(
                    true,
                    I18N("服务器升级成功，当前版本 %1").arg(current.isEmpty() ? to : current));
                return;
            }
            if (state == QStringLiteral("failed") || state == QStringLiteral("rolled_back"))
            {
                this->finishServerUpdate(
                    false,
                    I18N("服务器升级%1: %2")
                        .arg(state == QStringLiteral("rolled_back") ? I18N("已回滚") : I18N("失败"),
                             message.isEmpty() ? state : message));
                return;
            }
            if (state == QStringLiteral("idle"))
            {
                this->finishServerUpdate(true, I18N("服务器已重启"));
                return;
            }
            this->updateStatusLabel_->setText(
                I18N("服务器升级状态: %1 %2").arg(state, message));
        }
        else
        {
            if (this->updateStatusLabel_ != nullptr &&
                (state == QStringLiteral("prepared") || state == QStringLiteral("receiving") ||
                 state == QStringLiteral("verifying") || state == QStringLiteral("applying")))
            {
                this->updateStatusLabel_->setText(
                    I18N("服务器状态: %1 %2").arg(state, message));
            }
        }
        this->updateControls();
        return;
    }

    if (cmd == QStringLiteral("model_update_begin"))
    {
        if (!this->modelBusy_ || this->modelUploading_ || this->modelWaitingEnd_)
            return;
        if (!ok)
        {
            this->failModelUpload(ControlErrorText(error, info));
            return;
        }
        this->modelFile_.setFileName(this->modelPath_);
        if (!this->modelFile_.open(QIODevice::ReadOnly))
        {
            const QString message = I18N("无法打开模型文件: ") + this->modelFile_.errorString();
            QJsonObject abort_params;
            abort_params["token"] = this->modelToken_;
            this->sendCommand(QStringLiteral("model_update_abort"), abort_params);
            this->failModelUpload(message);
            return;
        }
        this->modelSentBytes_ = 0;
        this->modelUploading_ = true;
        this->modelProgress_->setValue(0);
        this->modelStatusLabel_->setText(I18N("正在上传模型..."));
        this->appendLog(QStringLiteral("model_update_begin ok, uploading model"));
        this->updateControls();
        this->modelTimer_->start(0);
        return;
    }

    if (cmd == QStringLiteral("model_update_end"))
    {
        if (!this->modelWaitingEnd_)
            return;
        this->modelWaitingEnd_ = false;
        if (!ok)
        {
            this->failModelUpload(ControlErrorText(error, info));
            return;
        }
        const QString model_path = params.value(QStringLiteral("model_path")).toString();
        this->modelProgress_->setValue(100);
        this->modelBusy_ = false;
        this->modelUploading_ = false;
        this->modelStatusLabel_->setText(
            I18N("模型更新成功: %1; 重启服务器后生效").arg(model_path));
        this->appendLog(QStringLiteral("model_update_end ok: ") + model_path);
        if (this->modelFile_.isOpen())
            this->modelFile_.close();
        this->updateControls();
        return;
    }

    if (cmd == QStringLiteral("model_update_abort"))
    {
        if (!this->modelAbortPending_)
            return;
        this->modelAbortPending_ = false;
        this->modelBusy_ = false;
        if (ok)
        {
            this->modelStatusLabel_->setText(I18N("模型更新已取消"));
            this->appendLog(QStringLiteral("model_update_abort ok"));
        }
        else
        {
            this->modelStatusLabel_->setText(
                I18N("取消模型更新失败: ") + ControlErrorText(error, info));
            this->appendLog(QStringLiteral("model_update_abort failed: ") + detail);
        }
        this->updateControls();
        return;
    }

    if (cmd == QStringLiteral("get_array_config"))
    {
        if (!ok)
        {
            this->arrayStatusLabel_->setText(
                I18N("读取阵列配置失败: ") + ControlErrorText(error, info));
            return;
        }
        const QJsonObject array = params.value(QStringLiteral("array_config")).toObject();
        this->arrayEdit_->setPlainText(
            QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Indented)));
        this->loadTaperControls(array);
        this->arrayStatusLabel_->setText(I18N("已读取阵列配置"));
        this->appendLog(QStringLiteral("get_array_config ok"));
        return;
    }

    if (cmd == QStringLiteral("set_array_config"))
    {
        const bool taper_apply = this->pendingTaperApply_;
        this->pendingTaperApply_ = false;
        if (!ok)
        {
            const QString message = ControlErrorText(error, info);
            this->arrayStatusLabel_->setText(I18N("应用阵列配置失败: ") + message);
            if (taper_apply)
                this->taperStatusLabel_->setText(I18N("应用扫描加权失败: ") + message);
            return;
        }
        const QString effective = params.value(QStringLiteral("effective")).toString();
        this->arrayStatusLabel_->setText(
            I18N("阵列配置已保存 (%1); 重启服务器后生效").arg(effective));
        if (taper_apply)
        {
            this->taperStatusLabel_->setText(
                I18N("扫描加权已保存 (%1); 重启服务器后生效").arg(effective));
            this->appendLog(QStringLiteral("set_array_config (scan taper) ok, effective=%1")
                                .arg(effective));
        }
        else
        {
            const QJsonDocument document =
                QJsonDocument::fromJson(this->arrayEdit_->toPlainText().toUtf8());
            if (document.isObject())
                this->loadTaperControls(document.object());
            this->appendLog(QStringLiteral("set_array_config ok, effective=%1").arg(effective));
        }
        return;
    }

    if (cmd == QStringLiteral("set_fir_config"))
    {
        if (!ok)
        {
            this->firStatusLabel_->setText(
                I18N("应用 FIR 长度失败: ") + ControlErrorText(error, info));
            return;
        }
        const QString length = ReadJsonNumberString(params.value(QStringLiteral("length")));
        const QString effective = params.value(QStringLiteral("effective")).toString();
        this->firStatusLabel_->setText(
            I18N("FIR 长度已保存为 %1 (%2); 重启服务器后生效").arg(length, effective));
        this->appendLog(QStringLiteral("set_fir_config ok: length=%1 effective=%2")
                            .arg(length, effective));
        return;
    }
}
