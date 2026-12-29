#include "ui/dialogs/server_management_dialog.h"

#include <algorithm>
#include <cmath>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStandardPaths>
#include <QTabBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include "core/app_config.h"
#include "core/file_hash.h"
#include "core/server_release_client.h"
#include "net/control_client.h"
#include "net/update_client.h"
#include "net/updater_control_client.h"
#include "ui/i18n.h"
#include "ui/theme.h"
#include "ui/widgets/array_geometry_widget.h"
#include "ui/widgets/toggle_switch.h"
#include "ui/widgets/panel_card.h"

namespace
{
    using beamedge::client::ToggleSwitch;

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

    QString ControlErrorTextEnglish(int error, const QString &info)
    {
        QString text;
        switch (error)
        {
        case 1:
            text = QStringLiteral("Invalid request JSON");
            break;
        case 2:
            text = QStringLiteral("Server does not support this command");
            break;
        case 3:
            text = QStringLiteral("Invalid parameter");
            break;
        case 4:
            text = QStringLiteral("Server not ready");
            break;
        case 5:
            text = QStringLiteral("Server busy");
            break;
        case 6:
            text = QStringLiteral("Server internal error");
            break;
        case 7:
            text = QStringLiteral("Invalid update token");
            break;
        case 8:
            text = QStringLiteral("Server is updating; operation unavailable");
            break;
        default:
            text = QStringLiteral("Command failed");
            break;
        }
        if (error != 0 && !info.isEmpty())
            text += QStringLiteral(": ") + info;
        return text;
    }

    bool ParseJsonBool(const QJsonValue &value, bool *out)
    {
        if (out == nullptr)
            return false;
        if (value.isBool())
        {
            *out = value.toBool();
            return true;
        }
        if (value.isString())
        {
            const QString text = value.toString().trimmed();
            if (text.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0)
            {
                *out = true;
                return true;
            }
            if (text.compare(QStringLiteral("false"), Qt::CaseInsensitive) == 0)
            {
                *out = false;
                return true;
            }
        }
        return false;
    }

    bool ParseJsonNumber(const QJsonValue &value, double *out)
    {
        if (out == nullptr)
            return false;
        if (value.isDouble())
        {
            const double number = value.toDouble();
            if (std::isfinite(number))
            {
                *out = number;
                return true;
            }
            return false;
        }
        if (value.isString())
        {
            bool ok = false;
            const double number = value.toString().trimmed().toDouble(&ok);
            if (ok && std::isfinite(number))
            {
                *out = number;
                return true;
            }
        }
        return false;
    }

    bool IsChannelKey(const QString &key)
    {
        return key.compare(QStringLiteral("adc-channel"), Qt::CaseInsensitive) == 0;
    }

    QString ReadJsonFieldString(const QJsonValue &value)
    {
        if (value.isString())
            return value.toString();
        if (value.isDouble())
            return QString::number(value.toDouble(), 'g', 12);
        if (value.isBool())
            return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
        return QString();
    }

    bool MicFieldIsBad(const QJsonValue &value)
    {
        if (value.isBool())
            return value.toBool();
        if (value.isDouble())
            return value.toDouble() != 0.0;
        if (value.isString())
        {
            const QString text = value.toString().trimmed().toLower();
            return text == QStringLiteral("1") || text == QStringLiteral("true");
        }
        return false;
    }

    QString FormatMicVoltage(const QJsonValue &value)
    {
        double number = 0.0;
        if (ParseJsonNumber(value, &number))
            return QString::number(number, 'f', 6);
        const QString text = ReadJsonFieldString(value).trimmed();
        return text.isEmpty() ? QStringLiteral("-") : text;
    }

    QString MicReasonText(const QString &reason)
    {
        QStringList parts;
        const QStringList tokens = reason.split(',', Qt::SkipEmptyParts);
        for (const QString &raw_token : tokens)
        {
            const QString token = raw_token.trimmed();
            if (token.isEmpty())
                continue;
            if (token == QStringLiteral("mean"))
                parts.append(I18N("均值异常"));
            else if (token == QStringLiteral("std_low"))
                parts.append(I18N("标准差过低"));
            else if (token == QStringLiteral("std_high"))
                parts.append(I18N("标准差过高"));
            else if (token == QStringLiteral("std_zero"))
                parts.append(I18N("标准差为零"));
            else
                parts.append(token);
        }
        return parts.join(QStringLiteral(" / "));
    }

    QStringList MicChannelNames()
    {
        return {
            QStringLiteral("A1"), QStringLiteral("A2"), QStringLiteral("A3"),
            QStringLiteral("A4"), QStringLiteral("A5"), QStringLiteral("A6"),
            QStringLiteral("A7"), QStringLiteral("A8"), QStringLiteral("B1"),
            QStringLiteral("B2"), QStringLiteral("B3"), QStringLiteral("B4"),
            QStringLiteral("B5"), QStringLiteral("B6"), QStringLiteral("B7"),
            QStringLiteral("B8")};
    }

    QString FormatNumberValue(double value, int decimals)
    {
        QString text = QString::number(value, 'f', std::clamp(decimals, 0, 9));
        if (text.contains(QLatin1Char('.')))
        {
            while (text.endsWith(QLatin1Char('0')))
                text.chop(1);
            if (text.endsWith(QLatin1Char('.')))
                text.chop(1);
        }
        if (text == QStringLiteral("-0"))
            text = QStringLiteral("0");
        return text;
    }

    int NumberDecimals(const QString &key, const QJsonValue &value)
    {
        int decimals = 2;
        if (value.isString())
        {
            const QString text = value.toString().trimmed();
            const int dot = text.indexOf(QLatin1Char('.'));
            if (dot >= 0)
                decimals = std::max(decimals, static_cast<int>(text.size() - dot - 1));
        }
        else if (value.isDouble())
        {
            decimals = std::max(decimals, 4);
        }
        if (key.contains(QStringLiteral("position"), Qt::CaseInsensitive) ||
            key.contains(QStringLiteral("radius"), Qt::CaseInsensitive))
            decimals = std::max(decimals, 4);
        if (key.contains(QStringLiteral("gain"), Qt::CaseInsensitive))
            decimals = std::max(decimals, 3);
        return std::clamp(decimals, 2, 9);
    }

    QComboBox *CreateChannelCombo(const QJsonValue &value, QWidget *parent)
    {
        auto *combo = new QComboBox(parent);
        for (const QString &group : {QStringLiteral("A"), QStringLiteral("B")})
        {
            for (int index = 1; index <= 8; ++index)
                combo->addItem(group + QString::number(index));
        }
        const QString text = value.isString() ? value.toString().trimmed() : QString();
        if (!text.isEmpty() && combo->findText(text) < 0)
            combo->addItem(text);
        const int current = text.isEmpty() ? combo->findText(QStringLiteral("A1"))
                                           : combo->findText(text);
        combo->setCurrentIndex(std::max(0, current));
        combo->setFixedWidth(72);
        return combo;
    }

    QWidget *CreateArrayFieldEditor(const QString &key, const QJsonValue &value,
                                    const QString &tooltip, QWidget *parent = nullptr)
    {
        QWidget *editor = nullptr;
        if (IsChannelKey(key))
        {
            editor = CreateChannelCombo(value, parent);
        }
        else
        {
            bool bool_value = false;
            double number_value = 0.0;
            if (ParseJsonBool(value, &bool_value))
            {
                auto *toggle = new ToggleSwitch(parent);
                toggle->setCheckedImmediately(bool_value);
                editor = toggle;
            }
            else if (ParseJsonNumber(value, &number_value))
            {
                auto *spin = new QDoubleSpinBox(parent);
                spin->setDecimals(NumberDecimals(key, value));
                spin->setRange(-1.0e9, 1.0e9);
                spin->setSingleStep(
                    (key.contains(QStringLiteral("position"), Qt::CaseInsensitive) ||
                     key.contains(QStringLiteral("radius"), Qt::CaseInsensitive))
                        ? 0.001
                        : 0.1);
                spin->setValue(number_value);
                spin->setFixedWidth(96);
                spin->setKeyboardTracking(false);
                editor = spin;
            }
            else
            {
                auto *edit = new QLineEdit(parent);
                edit->setMaximumWidth(140);
                if (value.isString())
                    edit->setText(value.toString());
                else if (value.isDouble())
                    edit->setText(QString::number(value.toDouble(), 'g', 12));
                else if (value.isBool())
                    edit->setText(value.toBool() ? QStringLiteral("true")
                                                 : QStringLiteral("false"));
                editor = edit;
            }
        }
        if (editor != nullptr && !tooltip.isEmpty())
            editor->setToolTip(tooltip);
        return editor;
    }

    void SetArrayFieldEditorValue(QWidget *editor, const QJsonValue &value)
    {
        if (editor == nullptr)
            return;
        if (auto *combo = qobject_cast<QComboBox *>(editor))
        {
            const QString text = value.isString() ? value.toString().trimmed() : QString();
            if (!text.isEmpty() && combo->findText(text) < 0)
                combo->addItem(text);
            const int index = combo->findText(text);
            if (index >= 0)
                combo->setCurrentIndex(index);
            return;
        }
        if (auto *toggle = qobject_cast<ToggleSwitch *>(editor))
        {
            bool checked = false;
            ParseJsonBool(value, &checked);
            toggle->setCheckedImmediately(checked);
            return;
        }
        if (auto *spin = qobject_cast<QDoubleSpinBox *>(editor))
        {
            double number = spin->value();
            if (ParseJsonNumber(value, &number))
                spin->setValue(number);
            return;
        }
        if (auto *edit = qobject_cast<QLineEdit *>(editor))
        {
            if (value.isString())
                edit->setText(value.toString());
            else if (value.isDouble())
                edit->setText(QString::number(value.toDouble(), 'g', 12));
            else if (value.isBool())
                edit->setText(value.toBool() ? QStringLiteral("true") : QStringLiteral("false"));
            else
                edit->clear();
        }
    }

    QJsonValue ArrayFieldEditorValue(QWidget *editor, const QJsonValue &original)
    {
        if (auto *combo = qobject_cast<QComboBox *>(editor))
            return QJsonValue(combo->currentText());
        if (auto *toggle = qobject_cast<ToggleSwitch *>(editor))
        {
            if (original.isBool())
                return QJsonValue(toggle->isChecked());
            return QJsonValue(toggle->isChecked() ? QStringLiteral("true")
                                                  : QStringLiteral("false"));
        }
        if (auto *spin = qobject_cast<QDoubleSpinBox *>(editor))
        {
            const double value = spin->value();
            if (original.isDouble())
                return QJsonValue(value);
            return QJsonValue(FormatNumberValue(value, spin->decimals()));
        }
        if (auto *edit = qobject_cast<QLineEdit *>(editor))
            return QJsonValue(edit->text());
        return original;
    }

    QString ServerUpdateCacheDir()
    {
        QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        if (base.isEmpty())
            base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (base.isEmpty())
            base = QDir::tempPath();
        return QDir(base).filePath(QStringLiteral("server-updates"));
    }

    bool ParseChecksumFile(const QString &path,
                           const QString &packageName,
                           QString *sha256,
                           QString *error)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
        {
            if (error != nullptr)
                *error = QStringLiteral("Failed to read checksum file");
            return false;
        }
        static const QRegularExpression whitespace(QStringLiteral("\\s+"));
        while (!file.atEnd())
        {
            const QString line = QString::fromUtf8(file.readLine()).trimmed();
            if (line.isEmpty())
                continue;
            const QStringList parts = line.split(whitespace, Qt::SkipEmptyParts);
            if (parts.size() < 2)
                continue;
            QString name = parts.at(1);
            if (name.startsWith(QLatin1Char('*')))
                name.remove(0, 1);
            if (name != packageName)
                continue;
            const QString hash = parts.at(0).trimmed().toLower();
            if (hash.size() != 64)
                break;
            if (sha256 != nullptr)
                *sha256 = hash;
            return true;
        }
        if (error != nullptr)
            *error = QStringLiteral("No update package hash found in checksum file");
        return false;
    }
}

namespace beamedge
{
    namespace client
    {
        // Lightweight tab container that keeps only the active page in its
        // layout so the sidebar card height follows the selected page.
        class DeviceTabs : public QWidget
        {
        public:
            explicit DeviceTabs(QWidget *parent = nullptr) : QWidget(parent)
            {
                auto *layout = new QVBoxLayout(this);
                layout->setContentsMargins(0, 0, 0, 0);
                layout->setSpacing(0);
                this->bar_ = new QTabBar(this);
                this->bar_->setDrawBase(false);
                this->bar_->setExpanding(false);
                this->bar_->setElideMode(Qt::ElideNone);
                this->bar_->setUsesScrollButtons(true);
                layout->addWidget(this->bar_);
                this->pagesHost_ = new QWidget(this);
                this->pagesLayout_ = new QVBoxLayout(this->pagesHost_);
                this->pagesLayout_->setContentsMargins(0, 0, 0, 0);
                this->pagesLayout_->setSpacing(0);
                layout->addWidget(this->pagesHost_);
                connect(this->bar_, &QTabBar::currentChanged, this,
                        [this](int index) { this->showPage(index); });
            }

            int addTab(QWidget *page, const QString &text)
            {
                this->pages_.append(page);
                if (page != nullptr)
                {
                    page->setParent(this->pagesHost_);
                    page->setVisible(false);
                    this->pagesLayout_->addWidget(page);
                }
                const int index = this->bar_->addTab(text);
                if (index == 0)
                    this->showPage(0);
                return index;
            }

            int count() const { return this->bar_->count(); }
            int currentIndex() const { return this->bar_->currentIndex(); }
            QWidget *widget(int index) const { return this->pages_.value(index); }
            QWidget *currentWidget() const
            {
                const int index = this->bar_->currentIndex();
                return index >= 0 && index < this->pages_.size() ? this->pages_.at(index)
                                                                 : nullptr;
            }
            QTabBar *tabBar() const { return this->bar_; }
            void setCurrentIndex(int index) { this->bar_->setCurrentIndex(index); }
            void setTabEnabled(int index, bool enabled)
            {
                this->bar_->setTabEnabled(index, enabled);
            }

        private:
            void showPage(int index)
            {
                for (int i = 0; i < this->pages_.size(); ++i)
                {
                    if (QWidget *page = this->pages_.at(i))
                        page->setVisible(i == index);
                }
                this->pagesLayout_->invalidate();
                this->pagesHost_->updateGeometry();
                this->updateGeometry();
                if (QWidget *parent = this->parentWidget())
                    parent->updateGeometry();
            }

            QTabBar *bar_ = nullptr;
            QWidget *pagesHost_ = nullptr;
            QVBoxLayout *pagesLayout_ = nullptr;
            QVector<QWidget *> pages_;
        };
    }
}

beamedge::client::ServerManagementDialog::ServerManagementDialog(
    ControlClient *client,
    const QString &host,
    quint16 controlPort,
    quint16 updatePort,
    const QString &updateToken,
    const ServerLimits &limits,
    const QString &serverVersion,
    QWidget *parent)
    : QWidget(parent),
      client_(client),
      host_(host),
      controlPort_(controlPort),
      updatePort_(updatePort == 0 ? defaultUpdatePort() : updatePort),
      updateToken_(updateToken),
      persistedToken_(updateToken),
      limits_(limits),
      serverVersion_(serverVersion)
{
    this->setObjectName(QStringLiteral("deviceManagementPanel"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    this->tabs_ = new DeviceTabs;
    this->tabs_->setObjectName(QStringLiteral("deviceTabs"));
    this->tabs_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);

    // ---------------------------------------------------------------- Server update
    auto *server_page = new QWidget;
    auto *server_layout = new QVBoxLayout(server_page);
    server_layout->setContentsMargins(0, 8, 0, 4);
    server_layout->setSpacing(8);

    auto *download_panel = new PanelCard(I18N("下载更新"));
    download_panel->setCompact(true);
    auto *download_form = new QFormLayout;
    download_form->setContentsMargins(0, 0, 0, 0);
    download_form->setHorizontalSpacing(8);
    download_form->setVerticalSpacing(6);
    this->serverVersionLabel_ = new QLabel(this->serverVersion_.isEmpty() ? I18N("未知")
                                                                          : this->serverVersion_);
    download_form->addRow(I18N("当前版本"), this->serverVersionLabel_);

    auto *version_row = new QHBoxLayout;
    version_row->setContentsMargins(0, 0, 0, 0);
    version_row->setSpacing(6);
    this->versionCombo_ = new QComboBox;
    this->versionCombo_->setMinimumWidth(0);
    this->versionCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    this->refreshVersionsButton_ = new QPushButton(I18N("刷新"));
    version_row->addWidget(this->versionCombo_, 1);
    version_row->addWidget(this->refreshVersionsButton_);
    download_form->addRow(I18N("目标版本"), version_row);

    this->downloadProgress_ = new QProgressBar;
    this->downloadProgress_->setRange(0, 100);
    this->downloadProgress_->setValue(0);
    download_form->addRow(I18N("下载进度"), this->downloadProgress_);

    auto *download_buttons = new QHBoxLayout;
    download_buttons->setContentsMargins(0, 0, 0, 0);
    download_buttons->setSpacing(6);
    download_buttons->addStretch(1);
    this->downloadButton_ = new QPushButton(I18N("下载"));
    this->downloadButton_->setProperty("accent", true);
    download_buttons->addWidget(this->downloadButton_);
    download_form->addRow(download_buttons);
    download_panel->contentLayout()->addLayout(download_form);
    server_layout->addWidget(download_panel);

    auto *local_package_panel = new PanelCard(I18N("本地升级包"));
    local_package_panel->setCompact(true);
    auto *local_package_form = new QFormLayout;
    local_package_form->setContentsMargins(0, 0, 0, 0);
    local_package_form->setHorizontalSpacing(8);
    local_package_form->setVerticalSpacing(6);
    auto *local_package_row = new QHBoxLayout;
    local_package_row->setContentsMargins(0, 0, 0, 0);
    local_package_row->setSpacing(6);
    this->localPackageEdit_ = new QLineEdit;
    this->localPackageEdit_->setReadOnly(true);
    this->localPackageEdit_->setPlaceholderText(QStringLiteral(".tar.gz"));
    this->localPackageEdit_->setMinimumWidth(0);
    this->browsePackageButton_ = new QPushButton(I18N("选择..."));
    local_package_row->addWidget(this->localPackageEdit_, 1);
    local_package_row->addWidget(this->browsePackageButton_);
    local_package_form->addRow(I18N("升级包文件"), local_package_row);
    local_package_panel->contentLayout()->addLayout(local_package_form);
    server_layout->addWidget(local_package_panel);

    auto *install_panel = new PanelCard(I18N("安装更新"));
    install_panel->setCompact(true);
    auto *install_form = new QFormLayout;
    install_form->setContentsMargins(0, 0, 0, 0);
    install_form->setHorizontalSpacing(8);
    install_form->setVerticalSpacing(6);
    this->updateProgress_ = new QProgressBar;
    this->updateProgress_->setRange(0, 100);
    this->updateProgress_->setValue(0);
    install_form->addRow(I18N("上传进度"), this->updateProgress_);
    this->updateStatusLabel_ = new QLabel;
    this->updateStatusLabel_->setWordWrap(true);
    install_form->addRow(I18N("状态"), this->updateStatusLabel_);
    this->forceUpdateCheck_ = new ToggleSwitch;
    this->forceUpdateCheck_->setToolTip(
        I18N("跳过板端与升级包中 configs/hardware/fpga_config.json 的一致性检查; "
             "强制更新会替换该配置, PCIe 无法重新枚举时可能重启板卡."));
    auto *force_row = new QHBoxLayout;
    force_row->setContentsMargins(0, 0, 0, 0);
    force_row->setSpacing(6);
    force_row->addWidget(this->forceUpdateCheck_);
    auto *force_label = new QLabel(I18N("忽略FPGA硬件差异"));
    force_label->setToolTip(this->forceUpdateCheck_->toolTip());
    force_row->addWidget(force_label);
    force_row->addStretch(1);
    install_form->addRow(I18N("强制更新"), force_row);

    auto *install_buttons = new QHBoxLayout;
    install_buttons->setContentsMargins(0, 0, 0, 0);
    install_buttons->setSpacing(6);
    this->installUpdateButton_ = new QPushButton(I18N("安装更新"));
    this->installUpdateButton_->setProperty("accent", true);
    this->cancelUpdateButton_ = new QPushButton(I18N("取消"));
    install_buttons->addWidget(this->installUpdateButton_);
    install_buttons->addWidget(this->cancelUpdateButton_);
    install_buttons->addStretch(1);
    install_form->addRow(install_buttons);
    install_panel->contentLayout()->addLayout(install_form);
    server_layout->addWidget(install_panel);

    auto *update_settings_panel = new PanelCard(I18N("升级设置"));
    update_settings_panel->setCompact(true);
    update_settings_panel->setCollapsible(true);
    auto *settings_form = new QFormLayout;
    settings_form->setContentsMargins(0, 0, 0, 0);
    settings_form->setHorizontalSpacing(8);
    settings_form->setVerticalSpacing(6);
    this->tokenEdit_ = new QLineEdit(this->updateToken_);
    this->tokenEdit_->setMinimumWidth(0);
    settings_form->addRow(I18N("升级令牌"), this->tokenEdit_);
    update_settings_panel->contentLayout()->addLayout(settings_form);
    update_settings_panel->setCollapsed(true);
    server_layout->addWidget(update_settings_panel);

    server_layout->addStretch(1);
    tabs_->addTab(server_page, I18N("服务器升级"));

    // ---------------------------------------------------------------- Model update
    auto *model_page = new QWidget;
    auto *model_layout = new QVBoxLayout(model_page);
    model_layout->setContentsMargins(0, 8, 0, 4);
    model_layout->setSpacing(8);
    auto *model_form = new QFormLayout;
    model_form->setContentsMargins(0, 0, 0, 0);
    model_form->setHorizontalSpacing(8);
    model_form->setVerticalSpacing(6);

    auto *model_row = new QHBoxLayout;
    model_row->setContentsMargins(0, 0, 0, 0);
    model_row->setSpacing(6);
    this->modelPathEdit_ = new QLineEdit;
    this->modelPathEdit_->setReadOnly(true);
    this->modelPathEdit_->setPlaceholderText(QStringLiteral(".rknn"));
    this->modelPathEdit_->setMinimumWidth(0);
    auto *browse_model_button = new QPushButton(I18N("选择..."));
    model_row->addWidget(this->modelPathEdit_, 1);
    model_row->addWidget(browse_model_button);
    model_form->addRow(I18N("模型文件"), model_row);

    this->modelProgress_ = new QProgressBar;
    this->modelProgress_->setRange(0, 100);
    this->modelProgress_->setValue(0);
    model_form->addRow(I18N("上传进度"), this->modelProgress_);

    this->modelStatusLabel_ = new QLabel;
    this->modelStatusLabel_->setWordWrap(true);
    model_form->addRow(I18N("状态"), this->modelStatusLabel_);

    auto *model_buttons = new QHBoxLayout;
    model_buttons->setContentsMargins(0, 0, 0, 0);
    model_buttons->setSpacing(6);
    this->startModelButton_ = new QPushButton(I18N("开始更新"));
    this->startModelButton_->setProperty("accent", true);
    this->cancelModelButton_ = new QPushButton(I18N("取消"));
    model_buttons->addWidget(this->startModelButton_);
    model_buttons->addWidget(this->cancelModelButton_);
    model_buttons->addStretch(1);
    model_form->addRow(model_buttons);

    model_layout->addLayout(model_form);
    model_layout->addStretch(1);
    tabs_->addTab(model_page, I18N("模型更新"));

    // ---------------------------------------------------------------- Device config
    auto *config_page = new QWidget;
    auto *config_layout = new QVBoxLayout(config_page);
    config_layout->setContentsMargins(0, 8, 0, 4);
    config_layout->setSpacing(8);

    auto *array_buttons = new QHBoxLayout;
    array_buttons->setContentsMargins(0, 0, 0, 0);
    array_buttons->setSpacing(6);
    this->readArrayButton_ = new QPushButton(I18N("读取"));
    this->applyArrayButton_ = new QPushButton(I18N("应用"));
    array_buttons->addWidget(this->readArrayButton_);
    array_buttons->addWidget(this->applyArrayButton_);
    array_buttons->addStretch(1);
    config_layout->addLayout(array_buttons);

    this->arrayStatusLabel_ = new QLabel(
        I18N("点击 读取阵列配置 获取板端 configs/array_config.json"));
    this->arrayStatusLabel_->setWordWrap(true);
    this->arrayStatusLabel_->setProperty("role", "hint");
    config_layout->addWidget(this->arrayStatusLabel_);

    this->arrayScrollArea_ = new QScrollArea;
    this->arrayScrollArea_->setWidgetResizable(true);
    this->arrayScrollArea_->setFrameShape(QFrame::NoFrame);
    this->arrayScrollArea_->setMinimumHeight(220);
    config_layout->addWidget(this->arrayScrollArea_, 1);
    this->rebuildArrayEditor();

    auto *fir_row = new QHBoxLayout;
    fir_row->setContentsMargins(0, 0, 0, 0);
    fir_row->setSpacing(6);
    auto *fir_label = new QLabel(I18N("FIR 长度"));
    this->firCombo_ = new QComboBox;
    this->applyFirButton_ = new QPushButton(I18N("应用"));
    fir_row->addWidget(fir_label);
    fir_row->addWidget(this->firCombo_);
    fir_row->addWidget(this->applyFirButton_);
    fir_row->addStretch(1);
    config_layout->addLayout(fir_row);
    this->firStatusLabel_ = new QLabel;
    this->firStatusLabel_->setWordWrap(true);
    this->firStatusLabel_->setProperty("role", "hint");
    config_layout->addWidget(this->firStatusLabel_);

    tabs_->addTab(config_page, I18N("设备配置"));

    // ---------------------------------------------------------------- Microphone health
    auto *mic_page = new QWidget;
    auto *mic_layout = new QVBoxLayout(mic_page);
    mic_layout->setContentsMargins(0, 8, 0, 4);
    mic_layout->setSpacing(8);

    auto *mic_top_row = new QHBoxLayout;
    mic_top_row->setContentsMargins(0, 0, 0, 0);
    mic_top_row->setSpacing(6);
    this->readMicButton_ = new QPushButton(I18N("读取"));
    this->micHintLabel_ = new QLabel(I18N("点击 读取 获取麦克风检测结果"));
    this->micHintLabel_->setProperty("role", "hint");
    this->micHintLabel_->setWordWrap(true);
    mic_top_row->addWidget(this->readMicButton_);
    mic_top_row->addWidget(this->micHintLabel_, 1);
    mic_layout->addLayout(mic_top_row);

    auto *mic_summary_panel = new PanelCard(I18N("麦克风检测结果"));
    mic_summary_panel->setCompact(true);
    auto *mic_summary_form = new QFormLayout;
    mic_summary_form->setContentsMargins(0, 0, 0, 0);
    mic_summary_form->setHorizontalSpacing(8);
    mic_summary_form->setVerticalSpacing(6);
    this->micStatusLabel_ = new QLabel(QStringLiteral("-"));
    this->micBadChannelsLabel_ = new QLabel(QStringLiteral("-"));
    this->micBadChannelsLabel_->setWordWrap(true);
    this->micBlocksLabel_ = new QLabel(QStringLiteral("-"));
    this->micErrorLabel_ = new QLabel(QStringLiteral("-"));
    this->micErrorLabel_->setWordWrap(true);
    mic_summary_form->addRow(I18N("状态"), this->micStatusLabel_);
    mic_summary_form->addRow(I18N("异常通道"), this->micBadChannelsLabel_);
    mic_summary_form->addRow(I18N("采样块数"), this->micBlocksLabel_);
    mic_summary_form->addRow(I18N("错误信息"), this->micErrorLabel_);
    mic_summary_panel->contentLayout()->addLayout(mic_summary_form);
    mic_layout->addWidget(mic_summary_panel);

    auto *mic_channels_panel = new PanelCard(I18N("通道参数"));
    mic_channels_panel->setCompact(true);
    auto *mic_grid = new QGridLayout;
    mic_grid->setContentsMargins(0, 0, 0, 0);
    mic_grid->setHorizontalSpacing(8);
    mic_grid->setVerticalSpacing(5);
    auto add_mic_header = [mic_grid](int column, const QString &text, Qt::Alignment alignment)
    {
        auto *label = new QLabel(text);
        label->setProperty("role", "hint");
        label->setAlignment(alignment);
        mic_grid->addWidget(label, 0, column);
    };
    add_mic_header(0, I18N("通道"), Qt::AlignLeft | Qt::AlignVCenter);
    add_mic_header(1, I18N("均值 (V)"), Qt::AlignRight | Qt::AlignVCenter);
    add_mic_header(2, I18N("标准差 (V)"), Qt::AlignRight | Qt::AlignVCenter);
    add_mic_header(3, I18N("状态"), Qt::AlignLeft | Qt::AlignVCenter);
    const QStringList mic_channel_names = MicChannelNames();
    this->micChannelRows_.clear();
    this->micChannelRows_.reserve(mic_channel_names.size());
    for (int i = 0; i < mic_channel_names.size(); ++i)
    {
        const int grid_row = i + 1;
        MicChannelRow row;
        row.channelLabel = new QLabel(mic_channel_names.at(i));
        row.channelLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        row.meanLabel = new QLabel(QStringLiteral("-"));
        row.meanLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row.meanLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        row.stdLabel = new QLabel(QStringLiteral("-"));
        row.stdLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row.stdLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        row.stateLabel = new QLabel(QStringLiteral("-"));
        row.stateLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        row.stateLabel->setWordWrap(true);
        mic_grid->addWidget(row.channelLabel, grid_row, 0);
        mic_grid->addWidget(row.meanLabel, grid_row, 1);
        mic_grid->addWidget(row.stdLabel, grid_row, 2);
        mic_grid->addWidget(row.stateLabel, grid_row, 3);
        this->micChannelRows_.append(row);
    }
    mic_grid->setColumnStretch(3, 1);
    mic_channels_panel->contentLayout()->addLayout(mic_grid);
    mic_layout->addWidget(mic_channels_panel);
    mic_layout->addStretch(1);
    this->micTabIndex_ = tabs_->addTab(mic_page, I18N("麦克风健康"));

    layout->addWidget(this->tabs_, 1);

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

    connect(browse_model_button, &QPushButton::clicked, this, &ServerManagementDialog::onBrowseModel);
    connect(this->tokenEdit_, &QLineEdit::textChanged, this, [this](const QString &text)
            { this->updateToken_ = text; });
    connect(this->tokenEdit_, &QLineEdit::editingFinished, this, [this]()
            {
                const QString token = this->updateToken_.trimmed();
                if (token == this->persistedToken_)
                    return;
                this->updateToken_ = token;
                this->persistedToken_ = token;
                emit this->updateTokenChanged(token);
            });
    connect(this->refreshVersionsButton_, &QPushButton::clicked, this, &ServerManagementDialog::onRefreshVersions);
    connect(this->versionCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ServerManagementDialog::onVersionChanged);
    connect(this->browsePackageButton_, &QPushButton::clicked,
            this, &ServerManagementDialog::onBrowseServerPackage);
    connect(this->downloadButton_, &QPushButton::clicked, this, &ServerManagementDialog::onDownloadUpdate);
    connect(this->installUpdateButton_, &QPushButton::clicked, this, &ServerManagementDialog::onInstallUpdate);
    connect(this->cancelUpdateButton_, &QPushButton::clicked, this, &ServerManagementDialog::onCancelServerUpdate);
    connect(this->startModelButton_, &QPushButton::clicked, this, &ServerManagementDialog::onStartModelUpdate);
    connect(this->cancelModelButton_, &QPushButton::clicked, this, &ServerManagementDialog::onCancelModelUpdate);
    connect(this->readArrayButton_, &QPushButton::clicked, this, &ServerManagementDialog::onReadArrayConfig);
    connect(this->applyArrayButton_, &QPushButton::clicked, this, &ServerManagementDialog::onApplyArrayConfig);
    connect(this->applyFirButton_, &QPushButton::clicked, this, &ServerManagementDialog::onApplyFirConfig);
    connect(this->readMicButton_, &QPushButton::clicked, this, &ServerManagementDialog::onReadMicHealth);
    connect(this->tabs_->tabBar(), &QTabBar::currentChanged, this,
            [this](int) { this->updateTabPageSizing(); });
    this->updateTabPageSizing();

    this->pollTimer_ = new QTimer(this);
    this->pollTimer_->setInterval(2000);
    connect(this->pollTimer_, &QTimer::timeout, this, &ServerManagementDialog::onUpdatePollTimer);

    this->modelTimer_ = new QTimer(this);
    this->modelTimer_->setSingleShot(false);
    connect(this->modelTimer_, &QTimer::timeout, this, &ServerManagementDialog::onModelTimer);

    this->releaseClient_ = new ServerReleaseClient(this);
    connect(this->releaseClient_, &ServerReleaseClient::releasesReady,
            this, &ServerManagementDialog::onReleasesReady);
    connect(this->releaseClient_, &ServerReleaseClient::downloadProgress,
            this, &ServerManagementDialog::onDownloadProgress);
    connect(this->releaseClient_, &ServerReleaseClient::downloadReady,
            this, &ServerManagementDialog::onDownloadReady);

    this->updateClient_ = new UpdateClient(this);
    connect(this->updateClient_, &UpdateClient::progress, this, &ServerManagementDialog::onUpdateProgress);
    connect(this->updateClient_, &UpdateClient::finished, this, &ServerManagementDialog::onUpdateFinished);
    connect(this->updateClient_, &UpdateClient::logMessage, this, &ServerManagementDialog::appendLog);

    this->updaterClient_ = new UpdaterControlClient(this);
    connect(this->updaterClient_, &UpdaterControlClient::finished,
            this, &ServerManagementDialog::onUpdaterControlFinished);

    if (this->client_ != nullptr)
    {
        connect(this->client_, &ControlClient::commandFinished,
                this, &ServerManagementDialog::onCommandFinished, Qt::QueuedConnection);
        connect(this->client_, &ControlClient::connectionChanged,
                this, &ServerManagementDialog::onConnectionChanged, Qt::QueuedConnection);
    }

    this->updateControls();
    QTimer::singleShot(0, this, [this]()
                       {
                           this->fetchServerReleases();
                           if (!this->host_.isEmpty() && this->updatePort_ != 0)
                               this->sendUpdaterCommand(QStringLiteral("update_status"),
                                                        QJsonObject(), 2000);
                           if (this->client_ != nullptr && this->client_->isConnected())
                               this->onReadArrayConfig();
                           if (this->client_ != nullptr && this->client_->isConnected())
                               this->onReadMicHealth();
                       });
}

void beamedge::client::ServerManagementDialog::setCurrentTab(int index)
{
    if (this->tabs_ != nullptr && index >= 0 && index < this->tabs_->count())
        this->tabs_->setCurrentIndex(index);
    this->updateTabPageSizing();
}

void beamedge::client::ServerManagementDialog::setConnectionTarget(const QString &host,
                                                                   quint16 controlPort,
                                                                   quint16 updatePort)
{
    this->controlPort_ = controlPort;
    const quint16 port = updatePort == 0 ? defaultUpdatePort() : updatePort;
    if (host == this->host_ && port == this->updatePort_)
        return;
    if (this->serverStage_ != ServerStage::Idle || this->updaterBusy_ ||
        !this->updaterQueue_.isEmpty())
        return;
    const bool host_changed = host != this->host_;
    this->host_ = host;
    this->updatePort_ = port;
    if (host_changed)
        this->serverVersion_.clear();
    this->updaterStatusReceived_ = false;
    this->lastUpdateState_.clear();
    this->updateServerStatusLabel();
    this->updateControls();
    if (!this->host_.isEmpty() && this->updatePort_ != 0)
        this->sendUpdaterCommand(QStringLiteral("update_status"), QJsonObject(), 2000);
}

void beamedge::client::ServerManagementDialog::setServerVersion(const QString &version)
{
    if (version == this->serverVersion_)
        return;
    this->serverVersion_ = version;
    this->updateServerStatusLabel();
    this->updateControls();
}

void beamedge::client::ServerManagementDialog::refreshDeviceData()
{
    if (this->client_ != nullptr && this->client_->isConnected() &&
        this->serverStage_ == ServerStage::Idle && !this->modelBusy_)
    {
        this->onReadArrayConfig();
        this->onReadMicHealth();
    }
    this->updateControls();
}

beamedge::client::ServerManagementDialog::~ServerManagementDialog()
{
    if (this->pollTimer_ != nullptr)
        this->pollTimer_->stop();
    if (this->modelTimer_ != nullptr)
        this->modelTimer_->stop();
    if (this->client_ != nullptr)
        this->client_->disconnect(this);
    if (this->releaseClient_ != nullptr)
    {
        this->releaseClient_->disconnect(this);
        this->releaseClient_->cancelDownload();
    }
    if (this->updateClient_ != nullptr)
    {
        this->updateClient_->disconnect(this);
        this->updateClient_->cancel();
    }
    if (this->updaterClient_ != nullptr)
    {
        this->updaterClient_->disconnect(this);
        this->updaterClient_->cancel();
    }
    if (this->modelFile_.isOpen())
        this->modelFile_.close();
}

// Software logs must be English-only: messages forwarded to the main log panel
// and log file must not contain Chinese text.
void beamedge::client::ServerManagementDialog::appendLog(const QString &text)
{
    if (text.trimmed().isEmpty())
        return;
    emit this->logMessage(QStringLiteral("[%1] %2")
                              .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")),
                                   text));
}

QString beamedge::client::ServerManagementDialog::tokenText() const
{
    return this->updateToken_.trimmed();
}

void beamedge::client::ServerManagementDialog::sendCommand(const QString &cmd, const QJsonObject &params)
{
    if (this->client_ == nullptr)
        return;
    this->client_->sendCommand(cmd, params);
}

void beamedge::client::ServerManagementDialog::sendUpdaterCommand(const QString &cmd,
                                                                  const QJsonObject &params,
                                                                  int timeoutMs)
{
    PendingUpdaterCommand command;
    command.cmd = cmd;
    command.params = params;
    command.timeoutMs = timeoutMs;
    this->updaterQueue_.enqueue(command);
    this->sendNextUpdaterCommand();
    this->notifyServerUpdateActivity();
}

void beamedge::client::ServerManagementDialog::sendNextUpdaterCommand()
{
    if (this->updaterBusy_ || this->updaterQueue_.isEmpty() || this->updaterClient_ == nullptr)
    {
        this->notifyServerUpdateActivity();
        return;
    }
    const PendingUpdaterCommand command = this->updaterQueue_.dequeue();
    this->updaterBusy_ = true;
    this->updaterClient_->request(this->host_, this->updatePort_, command.cmd,
                                  command.params, command.timeoutMs);
    this->notifyServerUpdateActivity();
}

void beamedge::client::ServerManagementDialog::updateTabPageSizing()
{
    if (this->tabs_ == nullptr)
        return;
    this->tabs_->updateGeometry();
    this->updateGeometry();
    if (QWidget *parent = this->parentWidget())
        parent->updateGeometry();
}

void beamedge::client::ServerManagementDialog::setServerStage(ServerStage stage)
{
    this->serverStage_ = stage;
    this->notifyServerUpdateActivity();
}

void beamedge::client::ServerManagementDialog::notifyServerUpdateActivity()
{
    const bool active =
        this->serverStage_ == ServerStage::Preparing ||
        this->serverStage_ == ServerStage::Uploading ||
        this->serverStage_ == ServerStage::Cancelling ||
        this->serverStage_ == ServerStage::Applying ||
        this->updaterBusy_ || !this->updaterQueue_.isEmpty();
    if (active == this->serverUpdateActive_)
        return;
    this->serverUpdateActive_ = active;
    emit this->serverUpdateActiveChanged(active);
}

void beamedge::client::ServerManagementDialog::updateServerStatusLabel()
{
    if (this->serverVersionLabel_ != nullptr)
    {
        this->serverVersionLabel_->setText(
            this->serverVersion_.isEmpty() ? I18N("未知") : this->serverVersion_);
    }
}

void beamedge::client::ServerManagementDialog::updateControls()
{
    const bool connected = this->client_ != nullptr && this->client_->isConnected();
    const bool server_busy = this->serverStage_ != ServerStage::Idle;
    const bool any_busy = server_busy || this->modelBusy_;
    const bool fetching_versions = this->releaseClient_ != nullptr && this->releaseClient_->isFetching();

    const ServerReleaseInfo *selected = this->selectedRelease();
    const bool package_valid =
        !this->packagePath_.isEmpty() &&
        this->packageSha256_.size() == 64 &&
        this->packageSize_ > 0 &&
        QFileInfo::exists(this->packagePath_);
    const bool package_ready =
        package_valid &&
        (this->packageFromLocal_ ||
         (selected != nullptr && this->packageVersion_ == selected->version));

    if (this->tokenEdit_ != nullptr)
        this->tokenEdit_->setEnabled(!any_busy);
    if (this->versionCombo_ != nullptr)
        this->versionCombo_->setEnabled(!any_busy && !fetching_versions && !this->serverReleases_.isEmpty());
    if (this->refreshVersionsButton_ != nullptr)
        this->refreshVersionsButton_->setEnabled(!any_busy && !fetching_versions);
    if (this->localPackageEdit_ != nullptr)
        this->localPackageEdit_->setEnabled(!any_busy);
    if (this->browsePackageButton_ != nullptr)
        this->browsePackageButton_->setEnabled(!any_busy);
    if (this->downloadButton_ != nullptr)
        this->downloadButton_->setEnabled(!server_busy && !this->modelBusy_ &&
                                          !fetching_versions && selected != nullptr);
    if (this->installUpdateButton_ != nullptr)
        this->installUpdateButton_->setEnabled(!server_busy && !this->modelBusy_ &&
                                               package_ready);
    if (this->forceUpdateCheck_ != nullptr)
        this->forceUpdateCheck_->setEnabled(!any_busy);
    if (this->cancelUpdateButton_ != nullptr)
    {
        const bool can_cancel =
            this->serverStage_ == ServerStage::DownloadingChecksum ||
            this->serverStage_ == ServerStage::DownloadingPackage ||
            this->serverStage_ == ServerStage::Uploading ||
            (this->serverStage_ == ServerStage::Idle &&
             (this->lastUpdateState_ == QStringLiteral("prepared") ||
              this->lastUpdateState_ == QStringLiteral("receiving") ||
              this->lastUpdateState_ == QStringLiteral("verifying")));
        this->cancelUpdateButton_->setEnabled(can_cancel);
    }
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
        if (this->micTabIndex_ >= 0)
            this->tabs_->setTabEnabled(this->micTabIndex_, !server_busy && !this->modelBusy_);
    }
    const bool config_enabled = connected && !any_busy;
    if (this->readArrayButton_ != nullptr)
        this->readArrayButton_->setEnabled(config_enabled);
    if (this->applyArrayButton_ != nullptr)
        this->applyArrayButton_->setEnabled(config_enabled);
    if (this->applyFirButton_ != nullptr)
        this->applyFirButton_->setEnabled(config_enabled);
    if (this->readMicButton_ != nullptr)
        this->readMicButton_->setEnabled(config_enabled);
    this->updateServerStatusLabel();
}

void beamedge::client::ServerManagementDialog::onConnectionChanged(bool connected, const QString &detail)
{
    if (this->serverStage_ == ServerStage::Applying)
    {
        if (this->updateStatusLabel_ != nullptr)
        {
            this->updateStatusLabel_->setText(
                connected ? I18N("正在查询升级状态...")
                          : I18N("等待服务器重启..."));
        }
        if (connected)
            this->sendUpdaterCommand(QStringLiteral("update_status"), QJsonObject(), 2000);
    }
    this->appendLog(connected ? QStringLiteral("Control connection restored")
                              : QStringLiteral("Control connection lost: ") + detail);
    this->updateControls();
}

void beamedge::client::ServerManagementDialog::fetchServerReleases()
{
    if (this->releaseClient_ == nullptr || this->releaseClient_->isFetching())
        return;
    this->updateStatusLabel_->setText(I18N("正在获取版本..."));
    this->updateControls();
    this->releaseClient_->fetchReleases();
}

void beamedge::client::ServerManagementDialog::onRefreshVersions()
{
    this->fetchServerReleases();
}

const beamedge::client::ServerReleaseInfo *beamedge::client::ServerManagementDialog::selectedRelease() const
{
    if (this->versionCombo_ == nullptr || this->serverReleases_.isEmpty())
        return nullptr;
    const int index = this->versionCombo_->currentIndex();
    if (index < 0 || index >= this->serverReleases_.size())
        return nullptr;
    return &this->serverReleases_.at(index);
}

void beamedge::client::ServerManagementDialog::onVersionChanged(int index)
{
    Q_UNUSED(index);
    if (this->serverStage_ != ServerStage::Idle)
        return;
    if (this->packageFromLocal_)
    {
        this->updateControls();
        return;
    }
    this->clearPackageSelection();
    const ServerReleaseInfo *selected = this->selectedRelease();
    if (selected != nullptr && !this->serverVersion_.isEmpty() &&
        selected->version == this->serverVersion_)
        this->updateStatusLabel_->setText(I18N("当前已是最新版本"));
    else if (selected != nullptr)
        this->updateStatusLabel_->setText(I18N("发现新版本: %1").arg(selected->tag));
    else
        this->updateStatusLabel_->clear();
    this->updateControls();
}

void beamedge::client::ServerManagementDialog::onReleasesReady(bool ok,
                                                               const QList<ServerReleaseInfo> &releases,
                                                               const QString &error)
{
    if (!ok || releases.isEmpty())
    {
        this->serverReleases_.clear();
        this->versionCombo_->clear();
        this->updateStatusLabel_->setText(I18N("获取版本失败: ") + error);
        this->updateControls();
        return;
    }
    const QString previous_version = this->versionCombo_->currentData().toString();
    this->serverReleases_ = releases;
    {
        const QSignalBlocker blocker(this->versionCombo_);
        this->versionCombo_->clear();
        for (const ServerReleaseInfo &release : releases)
            this->versionCombo_->addItem(release.tag, release.version);
        int index = previous_version.isEmpty() ? 0 : this->versionCombo_->findData(previous_version);
        if (index < 0)
            index = 0;
        this->versionCombo_->setCurrentIndex(index);
    }
    if (!this->packageFromLocal_)
        this->clearPackageSelection();

    const ServerReleaseInfo *selected = this->selectedRelease();
    if (this->packageFromLocal_)
    {
        this->updateControls();
        return;
    }
    if (selected != nullptr && !this->serverVersion_.isEmpty() &&
        selected->version == this->serverVersion_)
        this->updateStatusLabel_->setText(I18N("当前已是最新版本"));
    else if (selected != nullptr)
        this->updateStatusLabel_->setText(I18N("发现新版本: %1").arg(selected->tag));
    else
        this->updateStatusLabel_->clear();
    this->updateControls();
}

void beamedge::client::ServerManagementDialog::clearPackageSelection()
{
    this->packagePath_.clear();
    this->packageVersion_.clear();
    this->packageSha256_.clear();
    this->packageSize_ = 0;
    this->pendingSha256_.clear();
    this->packageFromLocal_ = false;
    if (this->localPackageEdit_ != nullptr)
    {
        this->localPackageEdit_->clear();
        this->localPackageEdit_->setToolTip(QString());
    }
}

void beamedge::client::ServerManagementDialog::onBrowseServerPackage()
{
    if (this->serverStage_ != ServerStage::Idle || this->modelBusy_)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, I18N("选择服务器升级包"), QString(), I18N("服务器升级包 (*.tar.gz)"));
    if (path.isEmpty())
        return;
    QFileInfo info(path);
    if (!info.isFile())
    {
        this->updateStatusLabel_->setText(I18N("请选择有效的服务器升级包"));
        return;
    }
    if (info.size() <= 0 || info.size() > 64LL * 1024 * 1024)
    {
        this->updateStatusLabel_->setText(I18N("升级包大小无效 (最大 64 MB)"));
        return;
    }
    QString sha;
    qint64 size = 0;
    QString error;
    if (!computeFileSha256(path, &sha, &size, &error))
    {
        const QString message = I18N("读取升级包失败: ") + error;
        this->updateStatusLabel_->setText(message);
        this->appendLog(QStringLiteral("Failed to read local server package: ") + error);
        return;
    }
    this->clearPackageSelection();
    this->packagePath_ = info.absoluteFilePath();
    this->packageSha256_ = sha;
    this->packageSize_ = size;
    this->packageFromLocal_ = true;
    static const QRegularExpression package_name_regex(
        QStringLiteral("^BeamEdge-Server-(.+)-aarch64\\.tar\\.gz$"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = package_name_regex.match(info.fileName());
    if (match.hasMatch())
        this->packageVersion_ = match.captured(1);
    if (this->localPackageEdit_ != nullptr)
    {
        this->localPackageEdit_->setText(info.fileName());
        this->localPackageEdit_->setToolTip(info.absoluteFilePath());
    }
    this->updateStatusLabel_->setText(
        I18N("已选择本地升级包: %1 (%2)").arg(info.fileName(), FormatBytes(size)));
    this->appendLog(QStringLiteral("Selected local server package: %1 (%2, sha256=%3)")
                        .arg(this->packagePath_, FormatBytes(size), sha));
    this->updateControls();
}

void beamedge::client::ServerManagementDialog::startReleaseDownload(const ServerReleaseInfo &release)
{
    const QString cache_dir = ServerUpdateCacheDir();
    if (!QDir().mkpath(cache_dir))
    {
        this->updateStatusLabel_->setText(I18N("无法创建下载目录"));
        return;
    }
    this->clearPackageSelection();
    this->pendingPackageName_ = release.packageName;
    this->packagePath_ = QDir(cache_dir).filePath(release.packageName);
    const QString checksum_path = QDir(cache_dir).filePath(
        QStringLiteral("SHA256SUMS-%1.txt").arg(release.version));

    this->setServerStage(ServerStage::DownloadingChecksum);
    this->downloadProgress_->setRange(0, 100);
    this->downloadProgress_->setValue(0);
    this->updateStatusLabel_->setText(I18N("正在获取校验信息..."));
    this->updateControls();
    this->appendLog(QStringLiteral("Downloading server checksum: %1").arg(release.checksumUrl));
    this->releaseClient_->downloadFile(QUrl(release.checksumUrl), checksum_path);
}

void beamedge::client::ServerManagementDialog::onDownloadProgress(qint64 received, qint64 total)
{
    if (this->serverStage_ != ServerStage::DownloadingPackage)
        return;
    this->setDownloadProgress(received, total);
}

void beamedge::client::ServerManagementDialog::setDownloadProgress(qint64 received, qint64 total)
{
    if (this->downloadProgress_ == nullptr)
        return;
    if (total <= 0)
    {
        this->downloadProgress_->setRange(0, 0);
        this->updateStatusLabel_->setText(I18N("正在下载..."));
        return;
    }
    const int percent = static_cast<int>(
        std::max<qint64>(0, std::min<qint64>(100, (received * 100) / total)));
    this->downloadProgress_->setRange(0, 100);
    this->downloadProgress_->setValue(percent);
    this->updateStatusLabel_->setText(I18N("正在下载 %1%").arg(percent));
}

void beamedge::client::ServerManagementDialog::finishDownloadFailure(
    const QString &message, const QString &englishMessage)
{
    this->setServerStage(ServerStage::Idle);
    this->downloadProgress_->setRange(0, 100);
    this->downloadProgress_->setValue(0);
    this->updateStatusLabel_->setText(message);
    this->appendLog(QStringLiteral("Server update download failed: ") +
                    (englishMessage.isEmpty() ? message : englishMessage));
    this->updateControls();
}

void beamedge::client::ServerManagementDialog::onDownloadReady(bool ok,
                                                               const QString &path,
                                                               const QString &error)
{
    if (this->serverStage_ != ServerStage::DownloadingChecksum &&
        this->serverStage_ != ServerStage::DownloadingPackage)
        return;

    if (!ok)
    {
        if (error == QStringLiteral("cancelled"))
        {
            this->setServerStage(ServerStage::Idle);
            this->downloadProgress_->setRange(0, 100);
            this->downloadProgress_->setValue(0);
            this->updateStatusLabel_->setText(I18N("已取消"));
            this->updateControls();
            return;
        }
        const bool checksum_stage =
            this->serverStage_ == ServerStage::DownloadingChecksum;
        const QString message =
            (checksum_stage ? I18N("获取校验信息失败: ")
                            : I18N("下载升级包失败: ")) +
            error;
        const QString english_message =
            (checksum_stage ? QStringLiteral("Failed to fetch checksum info: ")
                            : QStringLiteral("Failed to download update package: ")) +
            error;
        this->finishDownloadFailure(message, english_message);
        return;
    }

    if (this->serverStage_ == ServerStage::DownloadingChecksum)
    {
        QString sha;
        QString parse_error;
        if (!ParseChecksumFile(path, this->pendingPackageName_, &sha, &parse_error))
        {
            this->finishDownloadFailure(I18N("校验信息无效: ") + parse_error,
                                        QStringLiteral("Invalid checksum info: ") + parse_error);
            return;
        }
        this->pendingSha256_ = sha;
        if (QFileInfo::exists(this->packagePath_))
        {
            QString cached_sha;
            qint64 cached_size = 0;
            QString hash_error;
            if (computeFileSha256(this->packagePath_, &cached_sha, &cached_size, &hash_error) &&
                cached_sha == this->pendingSha256_)
            {
                const ServerReleaseInfo *release = this->selectedRelease();
                this->packageVersion_ = release != nullptr ? release->version : QString();
                this->packageSha256_ = cached_sha;
                this->packageSize_ = cached_size;
                this->downloadProgress_->setRange(0, 100);
                this->downloadProgress_->setValue(100);
                this->setServerStage(ServerStage::Idle);
                this->updateStatusLabel_->setText(I18N("下载完成，请点击安装更新"));
                this->updateControls();
                return;
            }
            QFile::remove(this->packagePath_);
        }
        const ServerReleaseInfo *release = this->selectedRelease();
        if (release == nullptr)
        {
            this->finishDownloadFailure(I18N("请选择版本"), QStringLiteral("No release selected"));
            return;
        }
        this->setServerStage(ServerStage::DownloadingPackage);
        this->downloadProgress_->setRange(0, 100);
        this->downloadProgress_->setValue(0);
        this->updateStatusLabel_->setText(I18N("正在下载 0%"));
        this->updateControls();
        this->appendLog(QStringLiteral("Downloading server package: %1").arg(release->packageUrl));
        this->releaseClient_->downloadFile(QUrl(release->packageUrl), this->packagePath_);
        return;
    }

    if (this->serverStage_ == ServerStage::DownloadingPackage)
    {
        QString sha;
        qint64 size = 0;
        QString hash_error;
        if (!computeFileSha256(this->packagePath_, &sha, &size, &hash_error) ||
            sha != this->pendingSha256_)
        {
            QFile::remove(this->packagePath_);
            this->finishDownloadFailure(I18N("升级包校验失败"),
                                        QStringLiteral("Update package verification failed"));
            return;
        }
        const ServerReleaseInfo *release = this->selectedRelease();
        this->packageVersion_ = release != nullptr ? release->version : QString();
        this->packageSha256_ = sha;
        this->packageSize_ = size;
        this->packageFromLocal_ = false;
        this->downloadProgress_->setRange(0, 100);
        this->downloadProgress_->setValue(100);
        this->appendLog(QStringLiteral("Server package downloaded: %1 (%2)")
                            .arg(this->packagePath_, FormatBytes(size)));
        this->setServerStage(ServerStage::Idle);
        this->updateStatusLabel_->setText(I18N("下载完成，请点击安装更新"));
        this->updateControls();
        return;
    }
}

void beamedge::client::ServerManagementDialog::onDownloadUpdate()
{
    if (this->serverStage_ != ServerStage::Idle)
        return;
    const ServerReleaseInfo *release = this->selectedRelease();
    if (release == nullptr)
    {
        this->updateStatusLabel_->setText(I18N("请选择版本"));
        return;
    }
    this->startReleaseDownload(*release);
}

void beamedge::client::ServerManagementDialog::onInstallUpdate()
{
    if (this->serverStage_ != ServerStage::Idle)
        return;
    if (this->host_.isEmpty() || this->updatePort_ == 0)
    {
        this->updateStatusLabel_->setText(I18N("升级服务地址无效"));
        return;
    }
    if (this->tokenText().isEmpty())
    {
        this->updateStatusLabel_->setText(I18N("升级令牌不能为空"));
        return;
    }
    const ServerReleaseInfo *release = this->selectedRelease();
    const bool package_valid =
        !this->packagePath_.isEmpty() &&
        QFileInfo::exists(this->packagePath_) &&
        this->packageSha256_.size() == 64 &&
        this->packageSize_ > 0;
    const bool package_ready =
        package_valid &&
        (this->packageFromLocal_ ||
         (release != nullptr && this->packageVersion_ == release->version));
    if (!package_ready)
    {
        if (this->packagePath_.isEmpty())
            this->updateStatusLabel_->setText(I18N("请先下载更新或选择本地升级包"));
        else if (!this->packageFromLocal_ && release != nullptr)
            this->updateStatusLabel_->setText(I18N("请先下载更新"));
        else
            this->updateStatusLabel_->setText(I18N("升级包无效"));
        return;
    }
    if (this->forceUpdateCheck_ != nullptr && this->forceUpdateCheck_->isChecked())
    {
        QMessageBox box(this);
        box.setWindowTitle(I18N("强制更新"));
        box.setText(I18N("强制更新会跳过硬件配置一致性检查并替换板端 fpga_config.json，"
                         "在 PCIe 无法重新枚举时可能重启板卡。是否继续？"));
        QPushButton *continue_button = box.addButton(I18N("继续"), QMessageBox::AcceptRole);
        box.addButton(I18N("取消"), QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() != continue_button)
            return;
    }
    this->beginServerUpdate();
}

void beamedge::client::ServerManagementDialog::beginServerUpdate()
{
    if (this->host_.isEmpty() || this->updatePort_ == 0)
    {
        this->setServerStage(ServerStage::Idle);
        this->updateStatusLabel_->setText(I18N("升级服务地址无效"));
        this->updateControls();
        return;
    }
    const QString token = this->tokenText();
    if (token.isEmpty())
    {
        this->setServerStage(ServerStage::Idle);
        this->updateStatusLabel_->setText(I18N("升级令牌不能为空"));
        this->updateControls();
        return;
    }
    if (this->packagePath_.isEmpty() || this->packageSha256_.size() != 64 || this->packageSize_ <= 0)
    {
        this->setServerStage(ServerStage::Idle);
        this->updateStatusLabel_->setText(I18N("升级包无效"));
        this->updateControls();
        return;
    }
    this->activeToken_ = token;
    this->serverErrorMessage_.clear();
    this->setServerStage(ServerStage::Preparing);
    this->updateProgress_->setRange(0, 100);
    this->updateProgress_->setValue(0);
    this->updateStatusLabel_->setText(I18N("正在准备升级..."));
    const bool force = this->forceUpdateCheck_ != nullptr && this->forceUpdateCheck_->isChecked();
    this->appendLog((force ? QStringLiteral("Sending update_prepare (force) to updater port ")
                           : QStringLiteral("Sending update_prepare to updater port ")) +
                    QString::number(this->updatePort_));
    this->updateControls();
    QJsonObject params;
    params["token"] = token;
    if (force)
        params["force"] = QStringLiteral("1");
    this->sendUpdaterCommand(QStringLiteral("update_prepare"), params, 5000);
}

void beamedge::client::ServerManagementDialog::setUpdateProgress(qint64 sent, qint64 total)
{
    int percent = 0;
    if (total > 0)
        percent = static_cast<int>(std::min<qint64>(100, (sent * 100) / total));
    this->updateProgress_->setRange(0, 100);
    this->updateProgress_->setValue(percent);
    if (this->updateStatusLabel_ != nullptr && total > 0)
        this->updateStatusLabel_->setText(I18N("正在上传 %1%").arg(percent));
}

void beamedge::client::ServerManagementDialog::startServerUpload(const QJsonObject &params)
{
    const int port = static_cast<int>(ReadJsonInteger(
        params.value(QStringLiteral("update_port")), this->updatePort_));
    if (port <= 0 || port > 65535)
    {
        this->finishServerUpdate(false, I18N("服务器返回的升级端口无效"),
                                  QStringLiteral("Server returned invalid update port"));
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
    this->setServerStage(ServerStage::Uploading);
    this->updateProgress_->setRange(0, 100);
    this->updateProgress_->setValue(0);
    this->updateStatusLabel_->setText(I18N("正在上传 0%"));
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
        this->setServerStage(ServerStage::Applying);
        this->updateProgress_->setRange(0, 100);
        this->updateProgress_->setValue(100);
        this->updateStatusLabel_->setText(I18N("正在重启服务器..."));
        this->appendLog(QStringLiteral("Upload finished, server state=%1 %2").arg(state, info));
        this->updateControls();
        this->pollTimer_->start();
        this->sendUpdaterCommand(QStringLiteral("update_status"), QJsonObject(), 2000);
        return;
    }

    if (error == QStringLiteral("cancelled"))
    {
        this->appendLog(QStringLiteral("Upload cancelled, sending update_cancel"));
        this->setServerStage(ServerStage::Cancelling);
        this->updateStatusLabel_->setText(I18N("正在取消升级..."));
        this->updateControls();
        QJsonObject params;
        params["token"] = this->activeToken_;
        this->sendUpdaterCommand(QStringLiteral("update_cancel"), params, 5000);
        return;
    }

    const QString message = info.isEmpty() ? error : info;
    this->serverErrorMessage_ = message;
    this->appendLog(QStringLiteral("Upload failed: %1 (%2)").arg(message, error));
    this->updateStatusLabel_->setText(I18N("升级失败: ") + message);
    this->setServerStage(ServerStage::Cancelling);
    this->updateControls();
    QJsonObject params;
    params["token"] = this->activeToken_;
    this->sendUpdaterCommand(QStringLiteral("update_cancel"), params, 5000);
}

void beamedge::client::ServerManagementDialog::finishServerUpdate(
    bool ok, const QString &message, const QString &englishMessage)
{
    this->pollTimer_->stop();
    this->setServerStage(ServerStage::Idle);
    if (ok && this->forceUpdateCheck_ != nullptr)
        this->forceUpdateCheck_->setChecked(false);
    if (this->updateStatusLabel_ != nullptr)
        this->updateStatusLabel_->setText(message);
    const QString log_message = englishMessage.isEmpty() ? message : englishMessage;
    this->appendLog(ok ? QStringLiteral("Server update finished: ") + log_message
                       : QStringLiteral("Server update error: ") + log_message);
    this->updateControls();
}

void beamedge::client::ServerManagementDialog::onCancelServerUpdate()
{
    if (this->serverStage_ == ServerStage::DownloadingChecksum ||
        this->serverStage_ == ServerStage::DownloadingPackage)
    {
        this->updateStatusLabel_->setText(I18N("正在取消..."));
        this->releaseClient_->cancelDownload();
        return;
    }
    if (this->serverStage_ == ServerStage::Uploading)
    {
        this->updateStatusLabel_->setText(I18N("正在取消升级..."));
        this->updateClient_->cancel();
        return;
    }
    if (this->serverStage_ == ServerStage::Idle &&
        (this->lastUpdateState_ == QStringLiteral("prepared") ||
         this->lastUpdateState_ == QStringLiteral("receiving") ||
         this->lastUpdateState_ == QStringLiteral("verifying")))
    {
        const QString token = this->tokenText();
        if (token.isEmpty())
        {
            this->updateStatusLabel_->setText(I18N("升级令牌不能为空"));
            return;
        }
        this->activeToken_ = token;
        this->serverErrorMessage_.clear();
        this->setServerStage(ServerStage::Cancelling);
        this->updateStatusLabel_->setText(I18N("正在取消升级..."));
        this->updateControls();
        QJsonObject params;
        params["token"] = token;
        this->appendLog(QStringLiteral("Sending update_cancel"));
        this->sendUpdaterCommand(QStringLiteral("update_cancel"), params, 5000);
    }
}

void beamedge::client::ServerManagementDialog::onUpdatePollTimer()
{
    if (this->serverStage_ != ServerStage::Applying)
    {
        this->pollTimer_->stop();
        return;
    }
    if (this->updaterBusy_ || !this->updaterQueue_.isEmpty())
        return;
    this->sendUpdaterCommand(QStringLiteral("update_status"), QJsonObject(), 2000);
}

void beamedge::client::ServerManagementDialog::onBrowseModel()
{
    const QString path = QFileDialog::getOpenFileName(
        this, I18N("选择 RKNN 模型"), QString(), I18N("RKNN 模型 (*.rknn)"));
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
    this->modelStatusLabel_->clear();
    this->modelProgress_->setValue(0);
    this->updateControls();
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
        this->modelStatusLabel_->setText(I18N("请选择模型文件"));
        return;
    }
    if (this->modelTotalBytes_ <= 0 || this->modelTotalBytes_ > 256LL * 1024 * 1024)
    {
        this->modelStatusLabel_->setText(I18N("模型文件大小无效"));
        return;
    }
    this->modelToken_ = token;
    this->modelSentBytes_ = 0;
    this->modelBusy_ = true;
    this->modelUploading_ = false;
    this->modelWaitingEnd_ = false;
    this->modelAbortPending_ = false;
    this->modelProgress_->setValue(0);
    this->modelStatusLabel_->setText(I18N("正在上传..."));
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
            this->modelTimer_->stop();
            this->modelUploading_ = false;
            QJsonObject abort_params;
            abort_params["token"] = this->modelToken_;
            this->sendCommand(QStringLiteral("model_update_abort"), abort_params);
            this->failModelUpload(I18N("读取模型文件失败"));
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
        this->modelStatusLabel_->setText(I18N("正在校验..."));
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
    this->modelStatusLabel_->setText(I18N("正在取消..."));
    this->updateControls();
    QJsonObject params;
    params["token"] = this->modelToken_;
    this->sendCommand(QStringLiteral("model_update_abort"), params);
}

void beamedge::client::ServerManagementDialog::onReadArrayConfig()
{
    if (this->client_ == nullptr || !this->client_->isConnected())
        return;
    this->arrayStatusLabel_->setText(I18N("读取中..."));
    this->sendCommand(QStringLiteral("get_array_config"));
}

void beamedge::client::ServerManagementDialog::onReadMicHealth()
{
    if (this->client_ == nullptr || !this->client_->isConnected())
    {
        if (this->micHintLabel_ != nullptr)
            this->micHintLabel_->setText(I18N("未连接服务器"));
        return;
    }
    if (this->micHintLabel_ != nullptr)
        this->micHintLabel_->setText(I18N("读取中..."));
    this->sendCommand(QStringLiteral("get_mic_health"));
}

void beamedge::client::ServerManagementDialog::setMicHealthError(const QString &message)
{
    if (this->micHintLabel_ != nullptr)
        this->micHintLabel_->setText(I18N("读取失败: ") + message);
    if (this->micStatusLabel_ != nullptr)
        this->micStatusLabel_->setText(I18N("读取失败"));
    if (this->micErrorLabel_ != nullptr)
        this->micErrorLabel_->setText(message.isEmpty() ? QStringLiteral("-") : message);
}

void beamedge::client::ServerManagementDialog::updateMicHealthDisplay(const QJsonObject &params)
{
    if (this->micHintLabel_ != nullptr)
        this->micHintLabel_->setText(I18N("已读取"));
    const bool dark = beamedge::client::darkTheme();
    const QString ok_color = dark ? QStringLiteral("#3fb950") : QStringLiteral("#1a7f37");
    const QString bad_color = dark ? QStringLiteral("#f85149") : QStringLiteral("#cf222e");

    const QString status = ReadJsonFieldString(params.value(QStringLiteral("status")))
                               .trimmed()
                               .toLower();
    const QString bad_channels =
        ReadJsonFieldString(params.value(QStringLiteral("bad_channels"))).trimmed();
    const QString error =
        ReadJsonFieldString(params.value(QStringLiteral("error"))).trimmed();
    const QString blocks =
        ReadJsonFieldString(params.value(QStringLiteral("blocks"))).trimmed();

    bool status_ok = false;
    bool status_bad = false;
    QString status_text;
    if (status == QStringLiteral("ok"))
    {
        status_ok = true;
        status_text = I18N("正常");
    }
    else if (status == QStringLiteral("error"))
    {
        status_bad = true;
        status_text = (error.isEmpty() && !bad_channels.isEmpty()) ? I18N("异常")
                                                                   : I18N("检测失败");
    }
    else
    {
        status_text = I18N("未知");
    }
    if (this->micStatusLabel_ != nullptr)
    {
        this->micStatusLabel_->setText(status_text);
        this->micStatusLabel_->setStyleSheet(
            status_ok || status_bad
                ? QStringLiteral("color: %1; font-weight: 600;")
                      .arg(status_ok ? ok_color : bad_color)
                : QString());
    }
    if (this->micBadChannelsLabel_ != nullptr)
    {
        this->micBadChannelsLabel_->setText(
            bad_channels.isEmpty() ? QStringLiteral("-") : bad_channels);
        this->micBadChannelsLabel_->setStyleSheet(
            bad_channels.isEmpty()
                ? QString()
                : QStringLiteral("color: %1; font-weight: 600;").arg(bad_color));
    }
    if (this->micBlocksLabel_ != nullptr)
        this->micBlocksLabel_->setText(blocks.isEmpty() ? QStringLiteral("-") : blocks);
    if (this->micErrorLabel_ != nullptr)
        this->micErrorLabel_->setText(error.isEmpty() ? QStringLiteral("-") : error);

    const QJsonObject channels = params.value(QStringLiteral("channels")).toObject();
    const QStringList names = MicChannelNames();
    for (int i = 0; i < this->micChannelRows_.size() && i < names.size(); ++i)
    {
        MicChannelRow &row = this->micChannelRows_[i];
        const QJsonObject channel =
            channels.value(names.at(i)).toObject();
        if (channel.isEmpty())
        {
            if (row.meanLabel != nullptr)
                row.meanLabel->setText(QStringLiteral("-"));
            if (row.stdLabel != nullptr)
                row.stdLabel->setText(QStringLiteral("-"));
            if (row.stateLabel != nullptr)
                row.stateLabel->setText(QStringLiteral("-"));
            for (QLabel *label : {row.channelLabel, row.meanLabel, row.stdLabel, row.stateLabel})
            {
                if (label != nullptr)
                    label->setStyleSheet(QString());
            }
            continue;
        }
        const bool channel_bad = MicFieldIsBad(channel.value(QStringLiteral("bad")));
        QString state_text =
            MicReasonText(ReadJsonFieldString(channel.value(QStringLiteral("reason"))));
        if (channel_bad && state_text.isEmpty())
            state_text = I18N("异常");
        else if (!channel_bad)
            state_text = I18N("正常");
        if (row.meanLabel != nullptr)
            row.meanLabel->setText(FormatMicVoltage(channel.value(QStringLiteral("mean"))));
        if (row.stdLabel != nullptr)
            row.stdLabel->setText(FormatMicVoltage(channel.value(QStringLiteral("std"))));
        if (row.stateLabel != nullptr)
            row.stateLabel->setText(state_text);
        const QString row_style =
            channel_bad ? QStringLiteral("color: %1; font-weight: 600;").arg(bad_color)
                        : QString();
        for (QLabel *label : {row.channelLabel, row.meanLabel, row.stdLabel, row.stateLabel})
        {
            if (label != nullptr)
                label->setStyleSheet(row_style);
        }
    }
}

void beamedge::client::ServerManagementDialog::rebuildArrayEditor()
{
    if (this->arrayScrollArea_ == nullptr)
        return;
    this->arrayInfoFields_.clear();
    this->arrayElementKeys_.clear();
    this->arrayElementRows_.clear();
    this->arrayGeometryWidget_ = nullptr;
    if (QWidget *old = this->arrayScrollArea_->takeWidget())
        delete old;

    auto *page = new QWidget;
    auto *page_layout = new QVBoxLayout(page);
    page_layout->setContentsMargins(0, 0, 0, 0);
    page_layout->setSpacing(10);

    const QJsonObject beam = this->arrayConfigTemplate_.value(
        QStringLiteral("beam_forming_array")).toObject();
    if (beam.isEmpty())
    {
        auto *hint = new QLabel(
            I18N("点击 读取阵列配置 获取板端 configs/array_config.json"));
        hint->setWordWrap(true);
        hint->setProperty("role", "hint");
        page_layout->addWidget(hint);
        page_layout->addStretch(1);
        this->arrayScrollArea_->setWidget(page);
        return;
    }
    const QJsonObject format = beam.value(QStringLiteral("format")).toObject();
    const QJsonObject info = beam.value(QStringLiteral("info")).toObject();
    const QJsonArray array = beam.value(QStringLiteral("array")).toArray();
    const auto description_for = [&format](const QString &key)
    {
        const QString value = format.value(key).toString().trimmed();
        return value.isEmpty() ? key
                               : key + QStringLiteral(": ") + value;
    };

    if (!info.isEmpty())
    {
        auto *panel = new PanelCard(I18N("阵列信息"));
        panel->setCompact(true);
        auto *form = new QFormLayout;
        form->setContentsMargins(0, 0, 0, 0);
        form->setHorizontalSpacing(8);
        form->setVerticalSpacing(5);
        form->setRowWrapPolicy(QFormLayout::WrapAllRows);
        for (auto it = info.begin(); it != info.end(); ++it)
        {
            ArrayInfoField field;
            field.key = it.key();
            field.original = it.value();
            const QString tooltip = description_for(field.key);
            auto *label = new QLabel(field.key);
            label->setToolTip(tooltip);
            label->setWordWrap(true);
            label->setMinimumWidth(0);
            field.editor = CreateArrayFieldEditor(field.key, field.original, tooltip);
            form->addRow(label, field.editor);
            this->arrayInfoFields_.push_back(field);
        }
        panel->contentLayout()->addLayout(form);
        page_layout->addWidget(panel);
    }

    if (!array.isEmpty())
    {
        QStringList keys;
        for (const QJsonValue &value : array)
        {
            const QJsonObject element = value.toObject();
            for (const QString &key : element.keys())
            {
                if (!keys.contains(key))
                    keys.push_back(key);
            }
        }
        std::sort(keys.begin(), keys.end(), [](const QString &left, const QString &right)
                  {
                      const auto rank = [](const QString &key)
                      {
                          if (key.contains(QStringLiteral("position-x"), Qt::CaseInsensitive))
                              return 0;
                          if (key.contains(QStringLiteral("position-y"), Qt::CaseInsensitive))
                              return 1;
                          if (key.contains(QStringLiteral("position-z"), Qt::CaseInsensitive))
                              return 2;
                          if (IsChannelKey(key))
                              return 3;
                          return 4;
                      };
                      const int left_rank = rank(left);
                      const int right_rank = rank(right);
                      if (left_rank != right_rank)
                          return left_rank < right_rank;
                      return left < right;
                  });
        this->arrayElementKeys_ = keys;

        auto *panel = new PanelCard(I18N("阵元参数配置"));
        panel->setCompact(true);
        auto *grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setHorizontalSpacing(6);
        grid->setVerticalSpacing(5);
        auto *index_header = new QLabel(QStringLiteral("#"));
        index_header->setProperty("role", "hint");
        grid->addWidget(index_header, 0, 0);
        int column = 1;
        for (const QString &key : keys)
        {
            auto *header = new QLabel(key);
            header->setToolTip(description_for(key));
            grid->addWidget(header, 0, column++);
        }
        grid->addItem(new QSpacerItem(0, 0, QSizePolicy::Expanding,
                                      QSizePolicy::Minimum), 0, column);
        for (int row = 0; row < array.size(); ++row)
        {
            const QJsonObject element = array.at(row).toObject();
            auto *row_label = new QLabel(QString::number(row + 1));
            row_label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            grid->addWidget(row_label, row + 1, 0);
            ArrayElementRow row_data;
            row_data.original = element;
            column = 1;
            for (const QString &key : keys)
            {
                QJsonValue sample;
                for (const QJsonValue &entry : array)
                {
                    const QJsonObject object = entry.toObject();
                    if (object.contains(key))
                    {
                        sample = object.value(key);
                        break;
                    }
                }
                const QString tooltip = description_for(key);
                QWidget *editor = CreateArrayFieldEditor(key, sample, tooltip);
                if (element.contains(key))
                    SetArrayFieldEditorValue(editor, element.value(key));
                else
                    SetArrayFieldEditorValue(editor, QJsonValue());
                grid->addWidget(editor, row + 1, column++);
                row_data.editors.push_back(editor);
            }
            this->arrayElementRows_.push_back(row_data);
        }
        grid->setColumnStretch(column, 1);

        int x_index = -1;
        int y_index = -1;
        int channel_index = -1;
        for (int index = 0; index < keys.size(); ++index)
        {
            const QString &key = keys.at(index);
            if (key.compare(QStringLiteral("position-x"), Qt::CaseInsensitive) == 0)
                x_index = index;
            else if (key.compare(QStringLiteral("position-y"), Qt::CaseInsensitive) == 0)
                y_index = index;
            else if (IsChannelKey(key))
                channel_index = index;
        }
        if (x_index >= 0 && y_index >= 0)
        {
            QVector<QDoubleSpinBox *> x_editors;
            QVector<QDoubleSpinBox *> y_editors;
            QVector<QComboBox *> channel_editors;
            QVector<QPointF> positions;
            QStringList channels;
            for (const ArrayElementRow &row_data : this->arrayElementRows_)
            {
                auto *x_spin = qobject_cast<QDoubleSpinBox *>(row_data.editors.at(x_index));
                auto *y_spin = qobject_cast<QDoubleSpinBox *>(row_data.editors.at(y_index));
                QComboBox *channel_combo = channel_index >= 0
                                               ? qobject_cast<QComboBox *>(
                                                     row_data.editors.at(channel_index))
                                               : nullptr;
                x_editors.push_back(x_spin);
                y_editors.push_back(y_spin);
                channel_editors.push_back(channel_combo);
                positions.push_back(QPointF(x_spin != nullptr ? x_spin->value() : 0.0,
                                            y_spin != nullptr ? y_spin->value() : 0.0));
                channels.push_back(channel_combo != nullptr ? channel_combo->currentText()
                                                            : QString());
            }
            auto *geometry = new ArrayGeometryWidget;
            geometry->setMinimumHeight(230);
            geometry->setElements(positions, channels);
            this->arrayGeometryWidget_ = geometry;
            auto *layout_panel = new PanelCard(I18N("阵元位置图"));
            layout_panel->setCompact(true);
            layout_panel->contentLayout()->addWidget(geometry);
            page_layout->addWidget(layout_panel);

            connect(geometry, &ArrayGeometryWidget::elementPositionChanged,
                    this, [geometry, x_editors, y_editors](int index, double x, double y)
                    {
                        if (index < 0 || index >= x_editors.size())
                            return;
                        QDoubleSpinBox *x_spin = x_editors.at(index);
                        QDoubleSpinBox *y_spin = y_editors.at(index);
                        if (x_spin != nullptr)
                        {
                            const QSignalBlocker blocker(x_spin);
                            x_spin->setValue(x);
                        }
                        if (y_spin != nullptr)
                        {
                            const QSignalBlocker blocker(y_spin);
                            y_spin->setValue(y);
                        }
                        geometry->setElementPosition(
                            index,
                            x_spin != nullptr ? x_spin->value() : x,
                            y_spin != nullptr ? y_spin->value() : y, false);
                    });
            for (int row = 0; row < x_editors.size(); ++row)
            {
                QDoubleSpinBox *x_spin = x_editors.at(row);
                QDoubleSpinBox *y_spin = y_editors.at(row);
                if (x_spin != nullptr)
                {
                    connect(x_spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
                            this, [geometry, row, x_editors, y_editors](double)
                            {
                                const QDoubleSpinBox *x = x_editors.at(row);
                                const QDoubleSpinBox *y = y_editors.at(row);
                                geometry->setElementPosition(
                                    row,
                                    x != nullptr ? x->value() : 0.0,
                                    y != nullptr ? y->value() : 0.0);
                            });
                }
                if (y_spin != nullptr)
                {
                    connect(y_spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
                            this, [geometry, row, x_editors, y_editors](double)
                            {
                                const QDoubleSpinBox *x = x_editors.at(row);
                                const QDoubleSpinBox *y = y_editors.at(row);
                                geometry->setElementPosition(
                                    row,
                                    x != nullptr ? x->value() : 0.0,
                                    y != nullptr ? y->value() : 0.0);
                            });
                }
                QComboBox *channel_combo = channel_editors.at(row);
                if (channel_combo != nullptr)
                {
                    connect(channel_combo, &QComboBox::currentTextChanged,
                            this, [geometry, row](const QString &text)
                            { geometry->setElementChannel(row, text); });
                }
            }
        }

        panel->contentLayout()->addLayout(grid);
        page_layout->addWidget(panel);
    }

    if (info.isEmpty() && array.isEmpty())
    {
        auto *hint = new QLabel(I18N("阵列配置格式无效"));
        hint->setWordWrap(true);
        hint->setProperty("role", "hint");
        page_layout->addWidget(hint);
    }
    page_layout->addStretch(1);
    this->arrayScrollArea_->setWidget(page);
}

QJsonObject beamedge::client::ServerManagementDialog::buildArrayConfigFromEditor() const
{
    QJsonObject root = this->arrayConfigTemplate_;
    QJsonObject beam = root.value(QStringLiteral("beam_forming_array")).toObject();
    QJsonObject info = beam.value(QStringLiteral("info")).toObject();
    for (const ArrayInfoField &field : this->arrayInfoFields_)
        info[field.key] = ArrayFieldEditorValue(field.editor, field.original);
    beam[QStringLiteral("info")] = info;
    QJsonArray array = beam.value(QStringLiteral("array")).toArray();
    for (int row = 0; row < this->arrayElementRows_.size() && row < array.size(); ++row)
    {
        const ArrayElementRow &row_data = this->arrayElementRows_.at(row);
        QJsonObject element = array.at(row).toObject();
        for (int index = 0; index < this->arrayElementKeys_.size() &&
                            index < row_data.editors.size(); ++index)
        {
            const QString key = this->arrayElementKeys_.at(index);
            element[key] = ArrayFieldEditorValue(row_data.editors.at(index),
                                                 element.value(key));
        }
        array[row] = element;
    }
    beam[QStringLiteral("array")] = array;
    root[QStringLiteral("beam_forming_array")] = beam;
    return root;
}

void beamedge::client::ServerManagementDialog::onApplyArrayConfig()
{
    if (this->client_ == nullptr || !this->client_->isConnected())
        return;
    const QJsonObject beam = this->arrayConfigTemplate_.value(
        QStringLiteral("beam_forming_array")).toObject();
    if (beam.isEmpty())
    {
        this->arrayStatusLabel_->setText(I18N("请先读取阵列配置"));
        return;
    }
    const QJsonObject array_config = this->buildArrayConfigFromEditor();
    this->pendingArrayConfig_ = array_config;
    this->arrayStatusLabel_->setText(I18N("应用中..."));
    QJsonObject params;
    params["array_config"] = array_config;
    this->appendLog(QStringLiteral("Sending set_array_config"));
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
    this->firStatusLabel_->setText(I18N("应用中..."));
    QJsonObject params;
    params["length"] = QString::number(length);
    this->appendLog(QStringLiteral("Sending set_fir_config length=%1").arg(length));
    this->sendCommand(QStringLiteral("set_fir_config"), params);
}

void beamedge::client::ServerManagementDialog::onUpdaterControlFinished(bool ok,
                                                                        int error,
                                                                        const QString &cmd,
                                                                        const QString &info,
                                                                        const QJsonObject &params)
{
    this->updaterBusy_ = false;
    const QString detail = ok ? info : (error < 0 ? info : ControlErrorText(error, info));
    const QString english_detail =
        ok ? info : (error < 0 ? info : ControlErrorTextEnglish(error, info));

    if (cmd == QStringLiteral("update_prepare"))
    {
        if (this->serverStage_ == ServerStage::Preparing)
        {
            if (!ok)
            {
                this->finishServerUpdate(false, I18N("准备升级失败: ") + detail,
                                             QStringLiteral("Failed to prepare update: ") + english_detail);
            }
            else
            {
                this->lastUpdateState_ = QStringLiteral("prepared");
                this->startServerUpload(params);
            }
        }
    }
    else if (cmd == QStringLiteral("update_cancel"))
    {
        if (this->serverStage_ == ServerStage::Cancelling)
        {
            this->setServerStage(ServerStage::Idle);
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
                    this->updateStatusLabel_->setText(I18N("已取消"));
                }
            }
            else
            {
                this->updateStatusLabel_->setText(I18N("取消失败: ") + detail);
            }
            this->updateControls();
        }
    }
    else if (cmd == QStringLiteral("update_status"))
    {
        if (!ok)
        {
            if (!this->updaterStatusReceived_ && this->serverStage_ == ServerStage::Idle)
            {
                this->updateStatusLabel_->setText(
                    I18N("无法连接升级服务 (端口 %1): %2")
                        .arg(this->updatePort_)
                        .arg(detail));
            }
        }
        else
        {
            this->updaterStatusReceived_ = true;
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
                        I18N("升级成功，当前版本 %1").arg(current.isEmpty() ? to : current),
                        QStringLiteral("Update succeeded, current version ") +
                            (current.isEmpty() ? to : current));
                }
                else if (state == QStringLiteral("failed") ||
                         state == QStringLiteral("rolled_back"))
                {
                    const bool rolled_back = state == QStringLiteral("rolled_back");
                    this->finishServerUpdate(
                        false,
                        I18N("升级%1: %2")
                            .arg(rolled_back ? I18N("已回滚") : I18N("失败"),
                                 message.isEmpty() ? state : message),
                        QStringLiteral("Update %1: %2")
                            .arg(rolled_back ? QStringLiteral("rolled back")
                                             : QStringLiteral("failed"),
                                 message.isEmpty() ? state : message));
                }
                else if (state == QStringLiteral("idle"))
                {
                    this->finishServerUpdate(true, I18N("服务器已重启"),
                                             QStringLiteral("Server restarted"));
                }
                else
                {
                    this->updateStatusLabel_->setText(I18N("正在重启服务器..."));
                    this->updateControls();
                }
            }
            else if (state == QStringLiteral("applying"))
            {
                this->setServerStage(ServerStage::Applying);
                this->updateStatusLabel_->setText(I18N("正在重启服务器..."));
                this->updateControls();
                if (!this->pollTimer_->isActive())
                    this->pollTimer_->start();
            }
            else if (state == QStringLiteral("prepared") ||
                     state == QStringLiteral("receiving") ||
                     state == QStringLiteral("verifying"))
            {
                this->updateStatusLabel_->setText(I18N("服务器正在升级中"));
                this->updateControls();
            }
            else
            {
                this->updateControls();
            }
        }
    }

    this->sendNextUpdaterCommand();
    this->notifyServerUpdateActivity();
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
            const QString message = I18N("无法打开模型文件");
            QJsonObject abort_params;
            abort_params["token"] = this->modelToken_;
            this->sendCommand(QStringLiteral("model_update_abort"), abort_params);
            this->failModelUpload(message);
            return;
        }
        this->modelSentBytes_ = 0;
        this->modelUploading_ = true;
        this->modelProgress_->setValue(0);
        this->modelStatusLabel_->setText(I18N("正在上传..."));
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
            I18N("更新成功，重启服务器后生效"));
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
            this->modelStatusLabel_->setText(I18N("已取消"));
        else
            this->modelStatusLabel_->setText(
                I18N("取消失败: ") + ControlErrorText(error, info));
        this->updateControls();
        return;
    }

    if (cmd == QStringLiteral("get_mic_health"))
    {
        if (!ok)
        {
            this->setMicHealthError(error < 0 ? info : ControlErrorText(error, info));
            return;
        }
        this->updateMicHealthDisplay(params);
        return;
    }

    if (cmd == QStringLiteral("get_array_config"))
    {
        if (!ok)
        {
            this->arrayStatusLabel_->setText(
                I18N("读取失败: ") + ControlErrorText(error, info));
            return;
        }
        this->arrayConfigTemplate_ =
            params.value(QStringLiteral("array_config")).toObject();
        this->pendingArrayConfig_ = QJsonObject();
        this->rebuildArrayEditor();
        this->arrayStatusLabel_->setText(I18N("已读取"));
        return;
    }

    if (cmd == QStringLiteral("set_array_config"))
    {
        if (!ok)
        {
            this->arrayStatusLabel_->setText(
                I18N("应用失败: ") + ControlErrorText(error, info));
            return;
        }
        if (!this->pendingArrayConfig_.isEmpty())
            this->arrayConfigTemplate_ = this->pendingArrayConfig_;
        this->pendingArrayConfig_ = QJsonObject();
        this->arrayStatusLabel_->setText(I18N("已保存，重启服务器后生效"));
        this->appendLog(QStringLiteral("set_array_config ok"));
        return;
    }

    if (cmd == QStringLiteral("set_fir_config"))
    {
        if (!ok)
        {
            this->firStatusLabel_->setText(
                I18N("应用失败: ") + ControlErrorText(error, info));
            return;
        }
        const QString length = ReadJsonNumberString(params.value(QStringLiteral("length")));
        this->firStatusLabel_->setText(I18N("已保存为 %1，重启服务器后生效").arg(length));
        this->appendLog(QStringLiteral("set_fir_config ok: length=%1").arg(length));
        return;
    }
    Q_UNUSED(detail);
}
