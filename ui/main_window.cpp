#include "ui/main_window.h"

#include <QDebug>

#include <algorithm>
#include <cmath>
#include <limits>
#include <functional>
#include <utility>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QEventLoop>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QJsonDocument>
#include <QJsonValue>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRegion>
#include <QResizeEvent>
#include <QShowEvent>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressDialog>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStorageInfo>
#include <QStringConverter>
#include <QStringList>
#include <QStyle>
#include <QStyleOptionSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTextDocument>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QVersionNumber>
#include "core/audio_calibration.h"
#include "core/file_logger.h"
#include "core/inference_utils.h"
#include "core/update_checker.h"
#include "net/control_client.h"
#include "net/updater_control_client.h"
#include "record/recording_naming.h"
#include "record/recording_writer.h"
#include "record/scan_csv.h"
#include "record/scan_reader.h"
#include "record/scan_recording_writer.h"
#include "record/ebf_csv.h"
#include "record/ebf_reader.h"
#include "ui/app_icon.h"
#include "ui/audio_playback.h"
#include "ui/dialogs/about_dialog.h"
#include "ui/widgets/hemisphere_widget.h"
#include "ui/widgets/inference_bar_widget.h"
#include "ui/widgets/panel_card.h"
#include "ui/dialogs/server_management_dialog.h"
#include "ui/dialogs/settings_dialog.h"
#include "ui/widgets/spectrum_widget.h"
#include "ui/widgets/toggle_switch.h"
#include "ui/dialogs/time_range_dialog.h"
#include "ui/widgets/waveform_widget.h"
#include "ui/i18n.h"
#include "ui/theme.h"

namespace
{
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

    void FitSpinBoxWidth(QDoubleSpinBox *spin)
    {
        if (spin == nullptr)
            return;
        spin->ensurePolished();
        const QString text = spin->prefix() + spin->textFromValue(spin->value()) + spin->suffix();
        const QFontMetrics metrics(spin->font());
        const int digit_width = std::max(1, metrics.horizontalAdvance(QStringLiteral("0")));
        const int probe_width = 200;
        QStyleOptionSpinBox option;
        option.initFrom(spin);
        option.rect = QRect(0, 0, probe_width, std::max(24, spin->sizeHint().height()));
        option.subControls = QStyle::SC_All;
        const QRect edit_rect = spin->style()->subControlRect(
            QStyle::CC_SpinBox, &option, QStyle::SC_SpinBoxEditField, spin);
        const int chrome = probe_width - std::max(0, edit_rect.width());
        const int width = chrome + metrics.horizontalAdvance(text) + digit_width + 2;
        spin->setFixedWidth(std::max(40, width));
    }

    void EnableFitSpinBoxWidth(QDoubleSpinBox *spin)
    {
        if (spin == nullptr)
            return;
        spin->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        spin->setMinimumWidth(0);
        QObject::connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
                         spin, [spin](double)
                         { FitSpinBoxWidth(spin); });
        FitSpinBoxWidth(spin);
    }

    QPushButton *MakeButton(const QString &text)
    {
        auto *button = new QPushButton(text);
        button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        return button;
    }

    class RoundedMenu : public QMenu
    {
    public:
        explicit RoundedMenu(QWidget *parent = nullptr)
            : QMenu(parent)
        {
            this->setWindowFlags(this->windowFlags() | Qt::FramelessWindowHint |
                                 Qt::NoDropShadowWindowHint);
            this->setAttribute(Qt::WA_TranslucentBackground, true);
            this->setAttribute(Qt::WA_NoSystemBackground, true);
            this->setAutoFillBackground(false);
        }

    protected:
        void showEvent(QShowEvent *event) override
        {
            this->applyThemeStyle();
            QMenu::showEvent(event);
        }

        void paintEvent(QPaintEvent *event) override
        {
            QPainter painter(this);
            painter.setRenderHint(QPainter::Antialiasing, true);
            const bool dark = beamedge::client::darkTheme();
            painter.setPen(QPen(dark ? QColor(70, 70, 70) : QColor(212, 212, 212), 1));
            painter.setBrush(dark ? QColor(45, 45, 45) : QColor(255, 255, 255));
            painter.drawRoundedRect(QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5),
                                    6.0, 6.0);
            QMenu::paintEvent(event);
        }

    private:
        void applyThemeStyle()
        {
            const bool dark = beamedge::client::darkTheme();
            const QString text = dark ? QStringLiteral("#d8d8d8") : QStringLiteral("#333333");
            const QString text_sel = dark ? QStringLiteral("#ffffff") : QStringLiteral("#1f1f1f");
            const QString selected = dark ? QStringLiteral("#3c3c3c") : QStringLiteral("#ebebeb");
            const QString separator = dark ? QStringLiteral("#3c3c3c") : QStringLiteral("#e0e0e0");
            this->setStyleSheet(QStringLiteral(
                "QMenu { background: transparent; border: none; padding: 6px; }"
                "QMenu::item { color: %1; background: transparent; border-radius: 4px;"
                " padding: 5px 20px 5px 12px; }"
                "QMenu::item:selected { background: %2; color: %3; }"
                "QMenu::item:disabled { color: %1; }"
                "QMenu::separator { height: 1px; background: %4; margin: 4px 8px; }")
                                    .arg(text, selected, text_sel, separator));
            QPalette palette = this->palette();
            palette.setColor(QPalette::Window, Qt::transparent);
            palette.setColor(QPalette::Base, Qt::transparent);
            palette.setColor(QPalette::Text, QColor(text));
            palette.setColor(QPalette::WindowText, QColor(text));
            palette.setColor(QPalette::Disabled, QPalette::Text,
                             dark ? QColor(125, 125, 125) : QColor(150, 150, 150));
            this->setPalette(palette);
        }
    };

    QMenu *MakeMenu(QWidget *parent)
    {
        return new RoundedMenu(parent);
    }

    QWidget *MakeControlPopup(QWidget *parent, QWidget *content);

    class RoundedComboBox : public QComboBox
    {
    public:
        using SubmenuCallback = std::function<void(const QString &)>;

        explicit RoundedComboBox(QWidget *parent = nullptr)
            : QComboBox(parent)
        {
        }

        void setSubmenu(int row,
                        const QString &title,
                        const QStringList &items,
                        const QString &current)
        {
            this->submenuRow_ = row;
            this->submenuTitle_ = title;
            this->submenuItems_ = items;
            this->submenuCurrent_ = current;
        }

        void setSubmenuCurrent(const QString &value)
        {
            this->submenuCurrent_ = value;
        }

        void setSubmenuSelectedCallback(SubmenuCallback callback)
        {
            this->submenuSelected_ = std::move(callback);
        }

        void showPopup() override
        {
            if (this->count() <= 0)
                return;
            if (!this->popup_.isNull())
                this->popup_->deleteLater();

            auto *content = new QWidget;
            auto *layout = new QHBoxLayout(content);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(10);
            auto *list = new QListWidget(content);
            list->setObjectName(QStringLiteral("comboPopupList"));
            list->setFrameShape(QFrame::NoFrame);
            list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            list->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
            for (int i = 0; i < this->count(); ++i)
            {
                auto *item = new QListWidgetItem(this->itemText(i), list);
                if (!this->itemIcon(i).isNull())
                    item->setIcon(this->itemIcon(i));
            }
            list->setCurrentRow(this->currentIndex());
            list->setMinimumWidth(std::max(120, this->width() - 20));
            int row_height = list->sizeHintForRow(0);
            if (row_height <= 0)
                row_height = 28;
            list->setFixedHeight(std::min(320, row_height * std::max(1, this->count()) + 8));
            layout->addWidget(list, 0, Qt::AlignTop);

            QWidget *submenu_panel = nullptr;
            QList<QPushButton *> channel_buttons;
            if (this->submenuRow_ >= 0 && !this->submenuItems_.isEmpty())
            {
                auto *panel = new QFrame(content);
                panel->setObjectName(QStringLiteral("comboSubmenuPanel"));
                auto *panel_layout = new QVBoxLayout(panel);
                panel_layout->setContentsMargins(10, 0, 0, 0);
                panel_layout->setSpacing(4);
                auto *title = new QLabel(this->submenuTitle_, panel);
                title->setProperty("role", "hint");
                panel_layout->addWidget(title);

                auto *grid = new QGridLayout;
                grid->setContentsMargins(0, 0, 0, 0);
                grid->setHorizontalSpacing(2);
                grid->setVerticalSpacing(2);
                auto *group = new QButtonGroup(panel);
                group->setExclusive(true);
                const int columns = 4;
                for (int i = 0; i < this->submenuItems_.size(); ++i)
                {
                    const QString channel = this->submenuItems_.at(i);
                    auto *button = new QPushButton(channel, panel);
                    button->setProperty("channelOption", true);
                    button->setCheckable(true);
                    button->setChecked(channel == this->submenuCurrent_);
                    button->setMinimumWidth(34);
                    group->addButton(button, i);
                    grid->addWidget(button, i / columns, i % columns);
                    channel_buttons.append(button);
                }
                panel_layout->addLayout(grid);
                panel->hide();
                layout->addWidget(panel, 0, Qt::AlignTop);
                submenu_panel = panel;
            }
            content->adjustSize();

            auto *popup = MakeControlPopup(this, content);
            this->popup_ = popup;
            auto choose = [this, list, popup](QListWidgetItem *item)
            {
                if (item == nullptr)
                    return;
                this->setCurrentIndex(list->row(item));
                popup->hide();
            };
            connect(list, &QListWidget::itemClicked, this, choose);
            connect(list, &QListWidget::itemActivated, this, choose);
            if (submenu_panel != nullptr)
            {
                const auto set_submenu_visible = [content, popup, submenu_panel](bool visible)
                {
                    if (submenu_panel->isVisible() == visible)
                        return;
                    submenu_panel->setVisible(visible);
                    content->adjustSize();
                    popup->adjustSize();
                };
                list->setMouseTracking(true);
                list->viewport()->setMouseTracking(true);
                connect(list, &QListWidget::itemEntered, this,
                        [this, list, set_submenu_visible](QListWidgetItem *item)
                        {
                            if (item == nullptr)
                                return;
                            set_submenu_visible(list->row(item) == this->submenuRow_);
                        });
                connect(list, &QListWidget::currentRowChanged, this,
                        [this, set_submenu_visible](int row)
                        { set_submenu_visible(row == this->submenuRow_); });
                for (QPushButton *button : channel_buttons)
                {
                    const QString channel = button->text();
                    connect(button, &QPushButton::clicked, this,
                            [this, popup, channel]()
                            {
                                this->submenuCurrent_ = channel;
                                if (this->submenuRow_ >= 0 &&
                                    this->currentIndex() != this->submenuRow_)
                                    this->setCurrentIndex(this->submenuRow_);
                                if (this->submenuSelected_)
                                    this->submenuSelected_(channel);
                                popup->hide();
                            });
                }
            }
            popup->adjustSize();
            popup->move(this->mapToGlobal(QPoint(0, this->height() + 2)));
            popup->show();
            list->setFocus();
        }

        void hidePopup() override
        {
            if (!this->popup_.isNull())
                this->popup_->hide();
            QComboBox::hidePopup();
        }

    private:
        QPointer<QWidget> popup_;
        int submenuRow_ = -1;
        QString submenuTitle_;
        QStringList submenuItems_;
        QString submenuCurrent_;
        SubmenuCallback submenuSelected_;
    };

    QWidget *MakeControlPopup(QWidget *parent, QWidget *content)
    {
        auto *popup = new QWidget(parent, Qt::Popup | Qt::FramelessWindowHint |
                                              Qt::NoDropShadowWindowHint);
        popup->setAttribute(Qt::WA_TranslucentBackground, true);
        auto *outer = new QVBoxLayout(popup);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->setSpacing(0);
        auto *card = new QFrame(popup);
        card->setObjectName(QStringLiteral("surfaceCard"));
        auto *layout = new QVBoxLayout(card);
        layout->setContentsMargins(10, 8, 10, 8);
        layout->setSpacing(6);
        layout->addWidget(content);
        outer->addWidget(card);
        popup->adjustSize();
        return popup;
    }

    void ShowControlPopup(QPushButton *button, QWidget *popup)
    {
        if (button == nullptr || popup == nullptr)
            return;
        popup->adjustSize();
        popup->move(button->mapToGlobal(QPoint(0, button->height() + 2)));
        popup->show();
    }

    /** Tab bar whose tabs all use the widest tab's width. */
    class EqualWidthTabBar : public QTabBar
    {
    public:
        explicit EqualWidthTabBar(QWidget *parent = nullptr)
            : QTabBar(parent)
        {
            this->setDrawBase(false);
        }

        QSize tabSizeHint(int index) const override
        {
            QSize hint = QTabBar::tabSizeHint(index);
            int width = hint.width();
            for (int i = 0; i < this->count(); ++i)
                width = std::max(width, QTabBar::tabSizeHint(i).width());
            hint.setWidth(width);
            return hint;
        }
    };

    class EqualWidthTabWidget : public QTabWidget
    {
    public:
        explicit EqualWidthTabWidget(QWidget *parent = nullptr)
            : QTabWidget(parent)
        {
            this->setTabBar(new EqualWidthTabBar(this));
        }
    };

    QString SpectrumWindowName(beamedge::client::SpectrumWindow window)
    {
        switch (window)
        {
        case beamedge::client::SpectrumWindow::Rectangular:
            return QStringLiteral("Rectangular");
        case beamedge::client::SpectrumWindow::Hamming:
            return QStringLiteral("Hamming");
        case beamedge::client::SpectrumWindow::Blackman:
            return QStringLiteral("Blackman");
        case beamedge::client::SpectrumWindow::Hann:
        default:
            return QStringLiteral("Hann");
        }
    }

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

    void SetButtonAccent(QPushButton *button, bool accent)
    {
        if (button == nullptr || button->property("accent").toBool() == accent)
            return;
        button->setProperty("accent", accent);
        button->style()->unpolish(button);
        button->style()->polish(button);
        button->update();
    }

    bool SameValue(double a, double b)
    {
        return std::abs(a - b) <=
               1e-6 * std::max(1.0, std::max(std::abs(a), std::abs(b)));
    }

    const QColor kIconIdle(120, 120, 120);
    const QColor kIconOnAccent(255, 255, 255);
    const QColor kIconRecording(226, 66, 66);
    constexpr double kPi = 3.14159265358979323846;
    constexpr int kMutualExclusionDelayMs = 400;

    bool StandbyStateTransitioning(const QString &state)
    {
        return state == QStringLiteral("entering_standby") ||
               state == QStringLiteral("exiting_standby") ||
               state == QStringLiteral("restarting_fpga");
    }

    QColor BlendColor(const QColor &a, const QColor &b, double t)
    {
        t = std::clamp(t, 0.0, 1.0);
        return QColor(static_cast<int>(a.red() + (b.red() - a.red()) * t),
                      static_cast<int>(a.green() + (b.green() - a.green()) * t),
                      static_cast<int>(a.blue() + (b.blue() - a.blue()) * t));
    }

    void SetButtonIcon(QPushButton *button, const QString &action, const QColor &color)
    {
        if (button == nullptr)
            return;
        button->setIcon(beamedge::client::makeSvgIcon(
            QStringLiteral(":/icons/action/%1.svg").arg(action), color, 16));
        button->setIconSize(QSize(16, 16));
    }

    void SetPlaybackPlayPauseIcon(QPushButton *button, bool playing)
    {
        if (button == nullptr)
            return;
        button->setIcon(beamedge::client::makeSvgIcon(
            playing ? QStringLiteral(":/icons/action/pause_fill.svg")
                    : QStringLiteral(":/icons/action/play_fill.svg"),
            QColor(255, 255, 255), 20));
        button->setIconSize(QSize(18, 18));
    }

    void SetPlaybackMuteIcon(QPushButton *button, bool muted)
    {
        if (button == nullptr)
            return;
        button->setIcon(beamedge::client::makeSvgIcon(
            muted ? QStringLiteral(":/icons/action/volume_mute.svg")
                  : QStringLiteral(":/icons/action/volume_on.svg"),
            QColor(255, 255, 255), 20));
        button->setIconSize(QSize(18, 18));
    }

    void SetApplyButtonState(QPushButton *button,
                             const QString &base_text,
                             const QString &pending_text,
                             bool pending,
                             bool applied)
    {
        if (button == nullptr)
            return;
        if (pending)
        {
            button->setIcon(QIcon());
            button->setText(pending_text);
        }
        else if (applied)
        {
            SetButtonIcon(button, QStringLiteral("apply"),
                          button->property("accent").toBool() ? kIconOnAccent : kIconIdle);
            button->setText(base_text);
        }
        else
        {
            button->setIcon(QIcon());
            button->setText(base_text);
        }
    }

    bool ReadJsonDouble(const QJsonObject &object, const QString &key, double *value)
    {
        if (value == nullptr || !object.contains(key))
            return false;
        const QJsonValue json_value = object.value(key);
        bool ok = false;
        double parsed = 0.0;
        if (json_value.isDouble())
        {
            parsed = json_value.toDouble();
            ok = std::isfinite(parsed);
        }
        else if (json_value.isString())
        {
            parsed = json_value.toString().toDouble(&ok);
            ok = ok && std::isfinite(parsed);
        }
        if (!ok)
            return false;
        *value = parsed;
        return true;
    }

    QString FormatFrequencyValue(double hz)
    {
        QString text = QString::number(hz, 'f', 3);
        while (text.contains(QLatin1Char('.')) && text.endsWith(QLatin1Char('0')))
            text.chop(1);
        if (text.endsWith(QLatin1Char('.')))
            text.chop(1);
        return text;
    }

    QString CanonicalBeamformerKey(const QString &key)
    {
        const QString trimmed = key.trimmed();
        const QString lower = trimmed.toLower();
        if (lower == QStringLiteral("dcrcb") || lower == QStringLiteral("mvdr") ||
            lower == QStringLiteral("cbf") || lower == QStringLiteral("no_bf"))
            return lower;
        return trimmed;
    }

    QString BeamformerDisplayText(const QString &key, const QString &channel)
    {
        const QString canonical = CanonicalBeamformerKey(key);
        if (canonical.isEmpty())
            return I18N("未知");
        const QString lower = canonical.toLower();
        if (lower == QStringLiteral("dcrcb"))
            return QStringLiteral("DCRCB");
        if (lower == QStringLiteral("mvdr"))
            return QStringLiteral("MVDR");
        if (lower == QStringLiteral("cbf"))
            return QStringLiteral("CBF");
        if (lower == QStringLiteral("no_bf"))
        {
            const QString trimmed_channel = channel.trimmed();
            return trimmed_channel.isEmpty()
                       ? QStringLiteral("No BF")
                       : QStringLiteral("No BF (%1)").arg(trimmed_channel);
        }
        return canonical;
    }

    QString MetadataBeamformerKey(const QJsonObject &metadata)
    {
        const QJsonValue value = metadata.value(QStringLiteral("beamformer"));
        if (value.isString())
            return CanonicalBeamformerKey(value.toString());
        return QString();
    }

    QString MetadataBeamformerChannel(const QJsonObject &metadata)
    {
        const QJsonValue value = metadata.value(QStringLiteral("no_bf_channel"));
        return value.isString() ? value.toString().trimmed() : QString();
    }

}

beamedge::client::MainWindow::MainWindow(const AppConfig &config,
                                         bool configCreated,
                                         const QString &configError,
                                         QWidget *parent)
    : QMainWindow(parent)
{
    this->config_ = config;
    if (isValidPowerMode(this->config_.powerMode))
        this->powerMode_ = this->config_.powerMode;
    this->syncServerScanDefaults_ = configCreated;
    this->algorithmValues_ = this->configAlgorithmValues();
    this->taskId_ = makeTaskId(QDateTime::currentSecsSinceEpoch());
    this->audioPlayer_ = new PlaybackAudioPlayer(this);
    this->standbyClient_ = new UpdaterControlClient(this);
    connect(this->standbyClient_, &UpdaterControlClient::finished, this,
            [this](bool ok, int error, const QString &cmd, const QString &info,
                   const QJsonObject &params)
            {
                const bool reachable = ok || error >= 0;
                if (ok)
                {
                    if (cmd == QStringLiteral("get_standby_status"))
                    {
                        this->standbyStatusErrorLogged_ = false;
                    }
                    else
                    {
                        this->standbyStatusErrorLogged_ = false;
                        this->logMessage(QStringLiteral("FPGA standby request %1: state=%2")
                                             .arg(cmd, params.value(QStringLiteral("state")).toString()));
                    }
                }
                else if (cmd == QStringLiteral("get_standby_status"))
                {
                    if (!this->standbyStatusErrorLogged_)
                    {
                        this->standbyStatusErrorLogged_ = true;
                        this->logMessage(QStringLiteral("FPGA standby status unavailable: error=%1 %2")
                                             .arg(error)
                                             .arg(I18n::englishText(info)));
                    }
                }
                else
                {
                    this->logMessage(QStringLiteral("FPGA standby request %1 failed: error=%2 %3")
                                         .arg(cmd)
                                         .arg(error)
                                         .arg(I18n::englishText(info)));
                }

                QString new_state = this->standbyState_;
                if (params.contains(QStringLiteral("state")))
                {
                    new_state = params.value(QStringLiteral("state")).toString().trimmed();
                }
                else if (ok)
                {
                    if (cmd == QStringLiteral("enter_standby"))
                        new_state = QStringLiteral("entering_standby");
                    else if (cmd == QStringLiteral("exit_standby"))
                        new_state = QStringLiteral("exiting_standby");
                    else if (cmd == QStringLiteral("restart_fpga"))
                        new_state = QStringLiteral("restarting_fpga");
                }
                if (this->boardMonitorActive_ || this->connected_ ||
                    this->connecting_)
                {
                    this->applyStandbyStateUpdate(new_state, reachable);
                }
                if (this->settingsDialog_ != nullptr)
                    this->settingsDialog_->handleStandbyResult(ok, error, cmd, info, params);
            });

    QSettings settings;
    qRegisterMetaType<QJsonObject>("QJsonObject");
    this->recentRecordings_ = settings.value(QStringLiteral("recent/recordings")).toStringList();

    this->beamQueue_ = std::make_shared<FrameQueue<BeamFrame>>(this->config_.beamQueueFrames);
    this->scanQueue_ = std::make_shared<FrameQueue<ScanFrame>>(16);
    this->inferenceQueue_ = std::make_shared<FrameQueue<InferenceFrame>>(16);
    this->recorder_ = std::make_shared<RecordingWriter>();
    this->recorder_->setErrorCallback([this](const QString &error)
                                      {
                                          QMetaObject::invokeMethod(this, [this, error]()
                                                                    {
                                                                        this->logMessage(LOG("Recording error: ") + error);
                                                                    }, Qt::QueuedConnection);
                                      });
    this->scanRecorder_ = std::make_shared<ScanRecordingWriter>();
    this->scanRecorder_->setErrorCallback([this](const QString &error)
                                          {
                                              QMetaObject::invokeMethod(this, [this, error]()
                                                                        {
                                                                            this->logMessage(LOG("Scan recording error: ") + error);
                                                                        }, Qt::QueuedConnection);
                                          });
    this->buildUi();
    this->recordPulseTimer_ = new QTimer(this);
    this->recordPulseTimer_->setInterval(40);
    connect(this->recordPulseTimer_, &QTimer::timeout, this, &MainWindow::updateRecordPulse);
    this->connectSpinnerTimer_ = new QTimer(this);
    this->connectSpinnerTimer_->setInterval(80);
    connect(this->connectSpinnerTimer_, &QTimer::timeout, this, &MainWindow::updateConnectSpinner);
    this->updateRecordingUi();
    this->updateScanRecordingUi();
    this->updateSpectrumControls();
    this->updateScanControlsUi();
    this->updateApplyFeedback();
    this->updateWaveformApplyFeedback();
    this->updateSaveStatusUi();

    this->waveformBuffer_.configure(this->algorithmValues_.samplingFrequency,
                                    this->config_.historySeconds);
    this->waveformWidget_->setBuffer(&this->waveformBuffer_);
    this->waveformWidget_->setDefaultWindowSeconds(this->config_.defaultWindowSeconds);
    this->waveformWidget_->setViewWindowSeconds(this->config_.defaultWindowSeconds);
    this->windowSecondsSpin_->setValue(this->config_.defaultWindowSeconds);

    this->dataTimer_ = new QTimer(this);
    this->dataTimer_->setTimerType(Qt::PreciseTimer);
    this->dataTimer_->setInterval(16);
    connect(this->dataTimer_, &QTimer::timeout, this, &MainWindow::onDataTimer);
    this->dataTimer_->start();

    this->statusWindowStartMs_ = QDateTime::currentMSecsSinceEpoch();
    this->statusTimer_ = new QTimer(this);
    this->statusTimer_->setInterval(500);
    connect(this->statusTimer_, &QTimer::timeout, this, &MainWindow::onStatusTimer);
    this->statusTimer_->start();

    this->reconnectTimer_ = new QTimer(this);
    this->reconnectTimer_->setSingleShot(true);
    connect(this->reconnectTimer_, &QTimer::timeout, this, &MainWindow::attemptReconnect);

    this->boardMonitorTimer_ = new QTimer(this);
    this->boardMonitorTimer_->setInterval(3000);
    connect(this->boardMonitorTimer_, &QTimer::timeout, this, &MainWindow::pollBoardStatus);

    this->playbackTimer_ = new QTimer(this);
    this->playbackTimer_->setInterval(30);
    connect(this->playbackTimer_, &QTimer::timeout, this, &MainWindow::onPlaybackTimer);

    this->scanPlaybackTimer_ = new QTimer(this);
    connect(this->scanPlaybackTimer_, &QTimer::timeout, this, &MainWindow::onScanPlaybackTimer);

    this->setupNetwork();
    this->setConnectedUi(false);
    this->updateConnectionStatus(I18N("未连接"));
    this->updateStatusLabels();
    QTimer::singleShot(0, this, [this]()
                       {
                           if (this->scanModeCombo_ != nullptr)
                           {
                               this->scanModeCombo_->clearFocus();
                               this->scanModeCombo_->style()->unpolish(this->scanModeCombo_);
                               this->scanModeCombo_->style()->polish(this->scanModeCombo_);
                           }
                           if (this->boardButton_ != nullptr)
                               this->boardButton_->setFocus(Qt::OtherFocusReason);
                       });
    this->logMessage(LOG("BeamEdge client started; protocol 1, single control connection + data push."));
    this->logMessage(LOG("Task ID: task%1, recording directory: %2")
                         .arg(this->taskId_, this->recordingDirectoryPath()));
    const QStringList partial_recordings =
        QDir(this->recordingDirectoryPath()).entryList(QStringList{QStringLiteral("*.part")},
                                                       QDir::Files);
    if (!partial_recordings.isEmpty())
    {
        this->logMessage(LOG("Found %1 incomplete recording file(s) (.part); open them from Open...")
                             .arg(partial_recordings.size()));
    }
    this->logMessage(LOG("Config file: %1%2")
                         .arg(appConfigFilePath(),
                              configCreated ? LOG("(created)") : QString()));
    if (!configError.isEmpty())
        this->logMessage(LOG("Config load: ") + configError);
    this->statusBar()->showMessage(I18N("就绪"));
    this->resize(1220, 820);

    const QByteArray geometry = settings.value(QStringLiteral("window/geometry")).toByteArray();
    if (!geometry.isEmpty())
        this->restoreGeometry(geometry);

    this->updateChecker_ = new UpdateChecker(this);
    connect(this->updateChecker_, &UpdateChecker::finished, this,
            [this](bool ok, const QString &version, const QString &url,
                   const QString &notes, const QString &error)
            {
                const bool manual = this->updateCheckManual_;
                this->updateCheckManual_ = false;
                if (this->checkUpdatesAction_ != nullptr)
                    this->checkUpdatesAction_->setEnabled(true);
                const auto show_update_warning = [this](const QString &message)
                {
                    QMessageBox box(this);
                    box.setWindowTitle(I18N("检查更新"));
                    box.setText(message);
                    box.setIconPixmap(
                        this->style()->standardIcon(QStyle::SP_MessageBoxWarning).pixmap(18, 18));
                    box.exec();
                };
                const auto show_update_info = [this](const QString &title, const QString &message)
                {
                    QMessageBox box(this);
                    box.setWindowTitle(title);
                    box.setText(message);
                    const QColor info_color = beamedge::client::darkTheme()
                                                  ? QColor(185, 185, 185)
                                                  : QColor(85, 85, 85);
                    box.setIconPixmap(beamedge::client::makeSvgIcon(
                                          QStringLiteral(":/icons/action/info.svg"),
                                          info_color, 18)
                                          .pixmap(18, 18));
                    box.exec();
                };
                if (!ok)
                {
                    this->logMessage(LOG("Update check failed: ") + error);
                    if (manual)
                        show_update_warning(I18N("检查更新失败: %1").arg(error));
                    return;
                }
                const QVersionNumber current =
                    QVersionNumber::fromString(QCoreApplication::applicationVersion());
                const QVersionNumber latest = QVersionNumber::fromString(version);
                if (latest.isNull())
                {
                    this->logMessage(LOG("Update check failed: invalid version: ") + version);
                    if (manual)
                        show_update_warning(I18N("无法解析版本号: %1").arg(version));
                    return;
                }
                if (latest <= current)
                {
                    this->logMessage(LOG("Update check: already up to date (%1)").arg(version));
                    if (manual)
                        show_update_info(I18N("检查更新"),
                                         I18N("当前已是最新版本 (%1).").arg(version));
                    return;
                }
                this->logMessage(LOG("Update check: new version %1").arg(version));
                QMessageBox box(this);
                const QColor info_color = beamedge::client::darkTheme()
                                              ? QColor(185, 185, 185)
                                              : QColor(85, 85, 85);
                box.setIconPixmap(beamedge::client::makeSvgIcon(
                                      QStringLiteral(":/icons/action/info.svg"),
                                      info_color, 18)
                                      .pixmap(18, 18));
                box.setWindowTitle(I18N("发现新版本"));
                box.setText(I18N("发现新版本 %1, 当前版本 %2.")
                                .arg(version, QCoreApplication::applicationVersion()));
                if (!notes.isEmpty())
                    box.setDetailedText(notes);
                QPushButton *download_button = box.addButton(
                    I18N("打开发布页"), QMessageBox::AcceptRole);
                box.addButton(I18N("稍后"), QMessageBox::RejectRole);
                box.exec();
                if (box.clickedButton() == download_button && !url.isEmpty())
                    QDesktopServices::openUrl(QUrl(url));
            });
    if (this->config_.checkUpdatesOnStartup)
    {
        QTimer::singleShot(3000, this, [this]()
                           {
                               if (this->config_.checkUpdatesOnStartup)
                                   this->checkForUpdates(false);
                           });
    }
    I18n::setLanguageChangedCallback([this]()
                                     {
                                         applyUiFont();
                                         this->retranslateDynamicUi();
                                     });
}

beamedge::client::MainWindow::~MainWindow()
{
    I18n::setLanguageChangedCallback(nullptr);
    if (this->audioPlayer_ != nullptr)
        this->audioPlayer_->stop();
    if (this->recorder_)
    {
        this->recorder_->stop();
        this->recorder_->setErrorCallback(nullptr);
    }
    if (this->scanRecorder_)
    {
        this->scanRecorder_->stop();
        this->scanRecorder_->setErrorCallback(nullptr);
    }
    this->shutdownNetwork();
}

void beamedge::client::MainWindow::buildUi()
{
    this->setWindowTitle(QStringLiteral("BeamEdge Client %1")
                             .arg(QCoreApplication::applicationVersion()));
    this->setWindowIcon(makeAppIcon());
    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("appRoot"));
    auto *central_layout = new QVBoxLayout(central);
    central_layout->setContentsMargins(8, 8, 8, 8);
    central_layout->setSpacing(8);

    // Top bar actions use the same accent buttons as "应用" so size and font match exactly.
    auto *top_bar = new QHBoxLayout;
    top_bar->setContentsMargins(0, 0, 0, 0);
    top_bar->setSpacing(8);
    auto *file_button = MakeButton(I18N("文件"));
    file_button->setProperty("accent", true);
    file_button->setIcon(makeSvgIcon(QStringLiteral(":/icons/action/file.svg"), kIconOnAccent, 16));
    auto *tools_button = MakeButton(I18N("工具"));
    tools_button->setProperty("accent", true);
    tools_button->setIcon(makeSvgIcon(QStringLiteral(":/icons/action/sliders.svg"), kIconOnAccent, 16));
    auto *settings_button = MakeButton(I18N("设置"));
    settings_button->setProperty("accent", true);
    settings_button->setIcon(makeSvgIcon(QStringLiteral(":/icons/action/gear.svg"), kIconOnAccent, 16));
    auto *help_button = MakeButton(I18N("帮助"));
    help_button->setProperty("accent", true);
    help_button->setIcon(makeSvgIcon(QStringLiteral(":/icons/action/help.svg"), kIconOnAccent, 16));
    top_bar->addWidget(file_button);
    top_bar->addWidget(tools_button);
    top_bar->addWidget(settings_button);
    top_bar->addWidget(help_button);
    top_bar->addStretch(1);
    central_layout->addLayout(top_bar);

    auto *left = new QWidget;
    auto *left_layout = new QVBoxLayout(left);
    left_layout->setContentsMargins(2, 2, 0, 2);
    left_layout->setSpacing(8);

    /* Connection */
    auto *connection_panel = new PanelCard(I18N("连接与重启"));
    auto *connection_form = MakeFormLayout();
    connection_panel->contentLayout()->addLayout(connection_form);
    auto *connection_buttons = new QHBoxLayout;
    this->boardButton_ = MakeButton(I18N("连接板卡"));
    this->boardButton_->setProperty("accent", true);
    SetButtonIcon(this->boardButton_, QStringLiteral("link"), kIconOnAccent);
    this->restartServerButton_ = MakeButton(I18N("重启服务器"));
    SetButtonIcon(this->restartServerButton_, QStringLiteral("reset"), kIconIdle);
    connection_buttons->setContentsMargins(0, 0, 0, 0);
    connection_buttons->setSpacing(8);
    connection_buttons->addWidget(this->boardButton_);
    connection_buttons->addWidget(this->restartServerButton_);
    connection_form->addRow(connection_buttons);

    auto *service_status_row = new QHBoxLayout;
    service_status_row->setContentsMargins(0, 0, 0, 0);
    service_status_row->setSpacing(6);
    this->updaterStatusIcon_ = new QLabel;
    this->updaterStatusIcon_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    this->updaterStatusLabel_ = new QLabel(I18N("离线"));
    this->updaterStatusLabel_->setProperty("role", "hint");
    this->mainServerStatusIcon_ = new QLabel;
    this->mainServerStatusIcon_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    this->mainServerStatusLabel_ = new QLabel(I18N("离线"));
    this->mainServerStatusLabel_->setProperty("role", "hint");
    service_status_row->addWidget(this->updaterStatusIcon_);
    service_status_row->addWidget(this->updaterStatusLabel_);
    service_status_row->addSpacing(10);
    service_status_row->addWidget(this->mainServerStatusIcon_);
    service_status_row->addWidget(this->mainServerStatusLabel_);
    service_status_row->addStretch(1);
    connection_form->addRow(service_status_row);

    this->connectionLabel_ = new QLabel(I18N("未连接"));
    this->serverInfoLabel_ = new QLabel;
    this->serverInfoLabel_->setWordWrap(true);
    this->restartServerButton_->setEnabled(false);
    this->boardButton_->setToolTip(
        I18N("连接板卡 %1:%2 (可在设置中修改)")
            .arg(this->config_.host)
            .arg(this->config_.port));
    this->restartServerButton_->setToolTip(
        I18N("重启服务器进程以重新加载配置文件和模型; 会断开当前连接并自动重连."));
    left_layout->addWidget(connection_panel);

    /* Sampling frequency */
    auto *algorithm_panel = new PanelCard(I18N("算法参数"));
    algorithm_panel->setCollapsible(true);
    auto *algorithm_form = MakeFormLayout();
    algorithm_panel->contentLayout()->addLayout(algorithm_form);
    this->fsSpin_ = MakeDoubleSpin(10.0, 120000.0, this->algorithmValues_.samplingFrequency,
                                   QStringLiteral(" Hz"));
    EnableFitSpinBoxWidth(this->fsSpin_);
    algorithm_form->addRow(I18N("采样率 fs"), this->fsSpin_);
    this->fsActualLabel_ = new QLabel(I18N("实际硬件分频: -"));
    this->fsActualLabel_->setProperty("role", "hint");
    this->fsActualLabel_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    this->fsActualLabel_->setToolTip(I18N("等待服务端返回 hardware_fs 实际采样率."));
    algorithm_form->addRow(QString(), this->fsActualLabel_);
    this->moreAlgorithmButton_ = MakeButton(I18N("其他算法参数"));
    SetButtonIcon(this->moreAlgorithmButton_, QStringLiteral("sliders"), kIconIdle);
    this->moreAlgorithmButton_->setToolTip(
        I18N("打开设置中的算法与扫描标签页."));
    this->applyParametersButton_ = MakeButton(I18N("应用"));
    this->applyParametersButton_->setProperty("accent", true);
    auto *algorithm_apply_row = new QHBoxLayout;
    algorithm_apply_row->setContentsMargins(0, 0, 0, 0);
    algorithm_apply_row->setSpacing(8);
    algorithm_apply_row->addWidget(this->moreAlgorithmButton_);
    algorithm_apply_row->addWidget(this->applyParametersButton_);
    algorithm_apply_row->addStretch(1);
    algorithm_form->addRow(algorithm_apply_row);
    this->applyParametersButton_->setToolTip(
        I18N("把当前采样率和设置中的其他算法参数下发到服务器."));
    this->fsSpin_->setToolTip(
        I18N("波束形成器采样率, 单位 Hz. 范围由服务端能力决定."));
    left_layout->addWidget(algorithm_panel);

    /* Beam control */
    auto *beam_panel = new PanelCard(I18N("波束控制"));
    beam_panel->setCollapsible(true);
    this->beamControlPanel_ = beam_panel;
    auto *beam_form = MakeFormLayout();
    beam_panel->contentLayout()->addLayout(beam_form);
    auto *beamformer_combo = new RoundedComboBox;
    this->beamformerCombo_ = beamformer_combo;
    this->beamformerCombo_->addItem(QStringLiteral("DCRCB"), QStringLiteral("dcrcb"));
    this->beamformerCombo_->addItem(QStringLiteral("MVDR"), QStringLiteral("mvdr"));
    this->beamformerCombo_->addItem(QStringLiteral("CBF"), QStringLiteral("cbf"));
    this->beamformerCombo_->addItem(QStringLiteral("No BF"), QStringLiteral("no_bf"));
    const QStringList no_bf_channels = {
        QStringLiteral("A1"), QStringLiteral("A2"), QStringLiteral("A3"), QStringLiteral("A4"),
        QStringLiteral("A5"), QStringLiteral("A6"), QStringLiteral("A7"), QStringLiteral("A8"),
        QStringLiteral("B1"), QStringLiteral("B2"), QStringLiteral("B3"), QStringLiteral("B4"),
        QStringLiteral("B5"), QStringLiteral("B6"), QStringLiteral("B7"), QStringLiteral("B8")};
    beamformer_combo->setSubmenu(this->beamformerCombo_->findData(QStringLiteral("no_bf")),
                                 I18N("旁路通道"), no_bf_channels, this->noBfChannel_);
    beamformer_combo->setSubmenuSelectedCallback([this](const QString &channel)
                                                 {
                                                     this->noBfChannel_ = channel;
                                                     this->updateBeamformerTooltip();
                                                     this->updateApplyFeedback();
                                                 });
    this->beamformerCombo_->setMinimumWidth(128);
    this->beamformerCombo_->setMaximumWidth(150);
    this->applyBeamformerButton_ = MakeButton(I18N("应用算法"));
    this->applyBeamformerButton_->setProperty("accent", true);
    auto *beamformer_row = new QHBoxLayout;
    beamformer_row->setContentsMargins(0, 0, 0, 0);
    beamformer_row->setSpacing(8);
    beamformer_row->addWidget(new QLabel(I18N("波束算法")));
    beamformer_row->addWidget(this->beamformerCombo_);
    beamformer_row->addWidget(this->applyBeamformerButton_);
    beamformer_row->addStretch(1);
    beam_form->addRow(beamformer_row);
    auto *run_buttons = new QHBoxLayout;
    run_buttons->setContentsMargins(0, 0, 0, 0);
    run_buttons->setSpacing(8);
    this->startButton_ = MakeButton(I18N("启动"));
    SetButtonIcon(this->startButton_, QStringLiteral("play"), kIconIdle);
    this->resetButton_ = MakeButton(I18N("复位"));
    SetButtonIcon(this->resetButton_, QStringLiteral("reset"), kIconIdle);
    run_buttons->addWidget(this->startButton_);
    run_buttons->addWidget(this->resetButton_);
    beam_form->addRow(run_buttons);
    this->altSpin_ = MakeDoubleSpin(-90.0, 90.0, 90.0, QStringLiteral(" °"));
    this->altSpin_->setSingleStep(0.1);
    EnableFitSpinBoxWidth(this->altSpin_);
    this->azSpin_ = MakeDoubleSpin(-180.0, 180.0, 0.0, QStringLiteral(" °"));
    this->azSpin_->setSingleStep(0.1);
    EnableFitSpinBoxWidth(this->azSpin_);
    auto *direction_row = new QHBoxLayout;
    direction_row->setContentsMargins(0, 0, 0, 0);
    direction_row->setSpacing(8);
    direction_row->addWidget(new QLabel(I18N("指向")));
    direction_row->addWidget(new QLabel(QStringLiteral("alt")));
    direction_row->addWidget(this->altSpin_);
    direction_row->addWidget(new QLabel(QStringLiteral("az")));
    direction_row->addWidget(this->azSpin_);
    direction_row->addStretch(1);
    beam_form->addRow(direction_row);
    this->applyRedirectButton_ = MakeButton(I18N("应用指向"));
    this->applyRedirectButton_->setProperty("accent", true);
    beam_form->addRow(this->applyRedirectButton_);
    this->recordButton_ = MakeButton(I18N("开始录制"));
    SetButtonIcon(this->recordButton_, QStringLiteral("record"), kIconOnAccent);
    this->recordButton_->setToolTip(
        I18N("开始/停止录制 BF 数据;文件名为 task<任务ID>_id<序号>.ebf."));
    this->openPlaybackButton_ = MakeButton(I18N("打开..."));
    SetButtonIcon(this->openPlaybackButton_, QStringLiteral("open"), kIconIdle);
    this->openPlaybackButton_->setToolTip(I18N("载入 .ebf 录制文件并在波形页回放."));
    beam_panel->addHeaderWidget(this->openPlaybackButton_);
    auto *record_row = new QHBoxLayout;
    record_row->setContentsMargins(0, 0, 0, 0);
    record_row->setSpacing(8);
    record_row->addStretch(1);
    record_row->addWidget(this->recordButton_);
    beam_form->addRow(record_row);
    connect(this->beamformerCombo_, &QComboBox::currentTextChanged,
            this, [this](const QString &)
            { this->updateBeamformerTooltip(); });
    connect(this->beamformerCombo_, &QComboBox::currentTextChanged,
            this, [this](const QString &)
            { this->updateApplyFeedback(); });
    connect(this->fsSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double)
            { this->updateApplyFeedback(); });
    connect(this->altSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double)
            { this->updateApplyFeedback(); });
    connect(this->azSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double)
            { this->updateApplyFeedback(); });
    this->updateBeamformerTooltip();
    this->altSpin_->setToolTip(
        I18N("波束期望指向的俯仰角,范围 -90°..90°;90° 表示天顶."));
    this->azSpin_->setToolTip(
        I18N("波束期望指向的方位角,范围 -180°..180°."));
    beam_panel->setHelpText(
        I18N("修改后需点击对应按钮下发, 不会自动生效."));
    left_layout->addWidget(beam_panel);

    /* Scan */
    auto *scan_panel = new PanelCard(I18N("扫描控制"));
    scan_panel->setCollapsible(true);
    this->scanControlPanel_ = scan_panel;
    auto *scan_form = MakeFormLayout();
    scan_panel->contentLayout()->addLayout(scan_form);
    auto *scan_buttons = new QHBoxLayout;
    scan_buttons->setContentsMargins(0, 0, 0, 0);
    scan_buttons->setSpacing(8);
    this->scanToggleButton_ = new ToggleSwitch;
    this->scanToggleButton_->setToolTip(I18N("开启或关闭空间扫描."));
    this->scanToggleLabel_ = new QLabel(I18N("开启扫描"));
    this->scanToggleLabel_->setToolTip(this->scanToggleButton_->toolTip());
    scan_buttons->addWidget(this->scanToggleButton_);
    scan_buttons->addWidget(this->scanToggleLabel_);
    scan_buttons->addStretch(1);
    scan_form->addRow(scan_buttons);
    auto *scan_file_buttons = new QHBoxLayout;
    scan_file_buttons->setContentsMargins(0, 0, 0, 0);
    scan_file_buttons->setSpacing(8);
    this->scanRecordButton_ = MakeButton(I18N("开始录制"));
    SetButtonIcon(this->scanRecordButton_, QStringLiteral("record"), kIconOnAccent);
    this->scanRecordButton_->setToolTip(
        I18N("录制服务器扫描 SPL (dB SPL),文件名为 task<任务ID>_scan<序号>.escn."));
    this->scanOpenPlaybackButton_ = MakeButton(I18N("打开..."));
    SetButtonIcon(this->scanOpenPlaybackButton_, QStringLiteral("open"), kIconIdle);
    this->scanOpenPlaybackButton_->setToolTip(
        I18N("打开 .escn 扫描录制并在半球图上回放."));
    scan_panel->addHeaderWidget(this->scanOpenPlaybackButton_);
    scan_file_buttons->addStretch(1);
    scan_file_buttons->addWidget(this->scanRecordButton_);
    scan_form->addRow(scan_file_buttons);
    scan_panel->setHelpText(
        I18N("扫描参数在 设置 中修改, 重新开启扫描后生效."));
    left_layout->addWidget(scan_panel);

    /* Device management (embedded tabs, content rendered inside the sidebar) */
    auto *device_panel = new PanelCard(I18N("设备管理"));
    device_panel->setCollapsible(true);
    this->deviceManagementHost_ = new QWidget;
    auto *device_host_layout = new QVBoxLayout(this->deviceManagementHost_);
    device_host_layout->setContentsMargins(0, 0, 0, 0);
    device_host_layout->setSpacing(0);
    device_panel->contentLayout()->addWidget(this->deviceManagementHost_);
    left_layout->addWidget(device_panel);
    left_layout->addStretch(1);

    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("sideScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(left);
    scroll->setMinimumWidth(300);
    scroll->setMaximumWidth(380);
    QTimer::singleShot(0, scroll, [scroll]()
                       {
                           if (QScrollBar *bar = scroll->verticalScrollBar())
                               bar->setValue(0);
                       });

    /* Right tabs */
    this->tabs_ = new QTabWidget;

    auto *wave_page = new QWidget;
    wave_page->setObjectName(QStringLiteral("tabPage"));
    auto *wave_layout = new QVBoxLayout(wave_page);
    wave_layout->setContentsMargins(6, 6, 6, 6);
    wave_layout->setSpacing(6);
    auto *wave_controls_card = new QFrame;
    wave_controls_card->setObjectName(QStringLiteral("surfaceCard"));
    auto *wave_controls_layout = new QVBoxLayout(wave_controls_card);
    wave_controls_layout->setContentsMargins(8, 6, 8, 6);
    wave_controls_layout->setSpacing(6);
    auto *wave_toolbar = new QHBoxLayout;
    this->autoFollowCheck_ = new ToggleSwitch;
    this->autoFollowCheck_->setCheckedImmediately(true);
    this->freezeCheck_ = new QCheckBox(I18N("冻结"));
    auto *window_label = new QLabel(I18N("显示长度"));
    this->windowSecondsSpin_ = MakeDoubleSpin(0.5, 120.0, this->config_.defaultWindowSeconds, QStringLiteral(" s"));
    this->windowApplyButton_ = MakeButton(I18N("应用"));
    this->windowApplyButton_->setProperty("accent", true);
    auto *reset_view_button = MakeButton(I18N("重置视图"));
    SetButtonIcon(reset_view_button, QStringLiteral("reset"), kIconIdle);
    this->playbackExportButton_ = MakeButton(I18N("导出 CSV..."));
    this->playbackExportButton_->setToolTip(I18N("将当前回放的 .ebf 逐采样导出为 CSV"));
    this->playbackExportButton_->setVisible(false);
    this->playbackCloseButton_ = MakeButton(I18N("退出回放"));
    this->playbackCloseButton_->setProperty("accent", true);
    SetButtonIcon(this->playbackCloseButton_, QStringLiteral("disconnect"), kIconOnAccent);
    this->playbackCloseButton_->setToolTip(I18N("退出回放并返回实时波形."));
    this->playbackCloseButton_->setVisible(false);
    this->autoFollowCheck_->setToolTip(I18N("实时波形自动滚动到最新数据;回放时该选项禁用."));
    this->freezeCheck_->setToolTip(I18N("冻结当前视图,后台仍继续接收数据;回放时冻结自动跟随."));
    this->windowSecondsSpin_->setToolTip(
        I18N("输入显示时间长度后点击应用;回放时应用会取消时间段选择."));
    this->windowApplyButton_->setToolTip(
        I18N("应用输入框中的显示长度;与算法参数的应用按钮相同."));
    reset_view_button->setToolTip(
        I18N("实时模式恢复自动跟随;回放模式恢复完整录制视图并清除已选时间段."));
    wave_toolbar->addWidget(this->autoFollowCheck_);
    auto *auto_follow_label = new QLabel(I18N("自动跟随"));
    auto_follow_label->setToolTip(this->autoFollowCheck_->toolTip());
    wave_toolbar->addWidget(auto_follow_label);
    wave_toolbar->addSpacing(8);
    wave_toolbar->addWidget(this->freezeCheck_);
    wave_toolbar->addSpacing(16);
    wave_toolbar->addWidget(window_label);
    wave_toolbar->addWidget(this->windowSecondsSpin_);
    wave_toolbar->addWidget(this->windowApplyButton_);
    wave_toolbar->addWidget(reset_view_button);
    wave_toolbar->addStretch(1);
    wave_toolbar->addWidget(this->playbackExportButton_);
    wave_toolbar->addWidget(this->playbackCloseButton_);
    wave_controls_layout->addLayout(wave_toolbar);

    auto *y_toolbar = new QHBoxLayout;
    auto *y_label = new QLabel(I18N("Y轴"));
    this->yModeCombo_ = new RoundedComboBox;
    this->yModeCombo_->addItems({I18N("自适应"),
                                 I18N("固定范围"),
                                 I18N("零中心固定"),
                                 I18N("零中心自适应")});
    this->yModeCombo_->setCurrentIndex(3);
    this->yModeCombo_->setToolTip(
        I18N("自适应跟随数据; 固定范围使用 a..b; 零中心模式让 0 幅度线保持在窗口中间."));
    y_label->setToolTip(this->yModeCombo_->toolTip());

    auto make_y_spin = [](double minimum, double maximum, double value)
    {
        auto *spin = new QDoubleSpinBox;
        spin->setRange(minimum, maximum);
        spin->setDecimals(1);
        spin->setSingleStep(0.1);
        spin->setValue(value);
        return spin;
    };

    this->yFixedRangePanel_ = new QWidget;
    auto *fixed_layout = new QHBoxLayout(this->yFixedRangePanel_);
    fixed_layout->setContentsMargins(0, 0, 0, 0);
    fixed_layout->addWidget(new QLabel(QStringLiteral("min")));
    this->yMinSpin_ = make_y_spin(-1.0e9, 1.0e9, -1.0);
    fixed_layout->addWidget(this->yMinSpin_);
    fixed_layout->addWidget(new QLabel(QStringLiteral("max")));
    this->yMaxSpin_ = make_y_spin(-1.0e9, 1.0e9, 1.0);
    fixed_layout->addWidget(this->yMaxSpin_);
    this->yFixedRangePanel_->setVisible(false);

    this->yZeroRangePanel_ = new QWidget;
    auto *zero_layout = new QHBoxLayout(this->yZeroRangePanel_);
    zero_layout->setContentsMargins(0, 0, 0, 0);
    zero_layout->addWidget(new QLabel(QStringLiteral("±")));
    this->yZeroRangeSpin_ = make_y_spin(0.1, 1.0e9, 1.0);
    zero_layout->addWidget(this->yZeroRangeSpin_);
    this->yZeroRangePanel_->setVisible(false);

    this->yMinSpin_->setToolTip(I18N("固定 Y 轴下限."));
    this->yMaxSpin_->setToolTip(I18N("固定 Y 轴上限, 必须大于下限."));
    this->yZeroRangeSpin_->setToolTip(I18N("零中心固定模式的幅度范围 +/-a."));
    this->yApplyButton_ = MakeButton(I18N("应用"));
    this->yApplyButton_->setProperty("accent", true);
    this->yApplyButton_->setToolTip(
        I18N("应用当前 Y 轴模式与范围;修改后需要重新点击应用."));
    this->spectrumToggleButton_ = MakeButton(I18N("频谱"));
    this->spectrumToggleButton_->setCheckable(true);
    SetButtonIcon(this->spectrumToggleButton_, QStringLiteral("spectrum"), kIconIdle);
    this->spectrumToggleButton_->setToolTip(
        I18N("开启后在下方显示当前显示窗口的频谱;FFT 在后台线程计算."));
    this->waveformCursorsButton_ = MakeButton(I18N("光标"));
    this->waveformCursorsButton_->setCheckable(true);
    SetButtonIcon(this->waveformCursorsButton_, QStringLiteral("cursors"), kIconIdle);
    this->waveformCursorsButton_->setToolTip(
        I18N("显示/隐藏波形的 A/B 测量光标."));
    y_toolbar->addWidget(y_label);
    y_toolbar->addWidget(this->yModeCombo_);
    y_toolbar->addWidget(this->yFixedRangePanel_);
    y_toolbar->addWidget(this->yZeroRangePanel_);
    y_toolbar->addWidget(this->yApplyButton_);
    y_toolbar->addWidget(this->spectrumToggleButton_);
    y_toolbar->addWidget(this->waveformCursorsButton_);
    y_toolbar->addStretch(1);
    wave_controls_layout->addLayout(y_toolbar);

    this->playbackBar_ = new QWidget;
    auto *playback_layout = new QHBoxLayout(this->playbackBar_);
    playback_layout->setContentsMargins(0, 0, 0, 0);
    this->playbackToggleButton_ = MakeButton(QString());
    this->playbackToggleButton_->setProperty("accent", true);
    this->playbackToggleButton_->setProperty("compact", true);
    this->playbackToggleButton_->setFixedSize(32, 26);
    SetPlaybackPlayPauseIcon(this->playbackToggleButton_, false);
    this->playbackToggleButton_->setToolTip(
        I18N("播放/暂停当前回放;已选择时间段时只播放该段."));
    this->playbackMuteButton_ = MakeButton(QString());
    this->playbackMuteButton_->setCheckable(true);
    this->playbackMuteButton_->setProperty("accent", true);
    this->playbackMuteButton_->setProperty("compact", true);
    this->playbackMuteButton_->setFixedSize(32, 26);
    this->playbackMuted_ =
        QSettings().value(QStringLiteral("playback/muted"), false).toBool();
    this->playbackMuteButton_->setChecked(this->playbackMuted_);
    SetPlaybackMuteIcon(this->playbackMuteButton_, this->playbackMuted_);
    this->playbackMuteButton_->setToolTip(
        this->playbackMuted_ ? I18N("取消静音") : I18N("静音"));
    this->playbackVolumeSlider_ = new QSlider(Qt::Horizontal);
    this->playbackVolumeSlider_->setRange(0, 100);
    this->playbackVolumeSlider_->setFixedWidth(90);
    this->playbackVolumePercent_ = std::clamp(
        QSettings().value(QStringLiteral("playback/volume"), 100).toInt(), 0, 100);
    this->playbackVolumeSlider_->setValue(this->playbackVolumePercent_);
    this->playbackVolumeSlider_->setToolTip(
        I18N("回放音量: %1%").arg(this->playbackVolumePercent_));
    this->playbackRangeButton_ = MakeButton(I18N("时间段..."));
    this->playbackRangeButton_->setToolTip(I18N("输入开始/结束时刻,或直接在波形上拖动选择"));
    this->playbackZoomOutButton_ = new QPushButton(QStringLiteral("-"));
    this->playbackZoomOutButton_->setFixedWidth(28);
    this->playbackZoomOutButton_->setProperty("compact", true);
    this->playbackZoomOutButton_->setToolTip(I18N("缩小波形时间轴."));
    this->playbackZoomInButton_ = new QPushButton(QStringLiteral("+"));
    this->playbackZoomInButton_->setFixedWidth(28);
    this->playbackZoomInButton_->setProperty("compact", true);
    this->playbackZoomInButton_->setToolTip(I18N("放大波形时间轴."));
    this->playbackPanLeftButton_ = new QPushButton(QStringLiteral("<"));
    this->playbackPanLeftButton_->setFixedWidth(28);
    this->playbackPanLeftButton_->setProperty("compact", true);
    this->playbackPanLeftButton_->setToolTip(I18N("向左移动波形."));
    this->playbackPanRightButton_ = new QPushButton(QStringLiteral(">"));
    this->playbackPanRightButton_->setFixedWidth(28);
    this->playbackPanRightButton_->setProperty("compact", true);
    this->playbackPanRightButton_->setToolTip(I18N("向右移动波形."));
    this->playbackInfoBar_ = new QFrame;
    this->playbackInfoBar_->setObjectName(QStringLiteral("playbackInfoBar"));
    auto *playback_info_layout = new QHBoxLayout(this->playbackInfoBar_);
    playback_info_layout->setContentsMargins(10, 5, 10, 5);
    playback_info_layout->setSpacing(18);
    this->playbackFileLabel_ = new QLabel;
    this->playbackFileLabel_->setMinimumWidth(0);
    this->playbackFileLabel_->setToolTip(I18N("当前打开的 .ebf 回放文件."));
    this->playbackBeamformerLabel_ = new QLabel;
    this->playbackBeamformerLabel_->setProperty("role", "hint");
    this->playbackBeamformerLabel_->setToolTip(
        I18N("录制文件中标注的波束形成器; 旧版本文件缺少该字段时显示为未知."));
    this->playbackSampleRateLabel_ = new QLabel;
    this->playbackSampleRateLabel_->setProperty("role", "hint");
    this->playbackSampleRateLabel_->setToolTip(I18N("录制文件的实际采样率."));
    this->playbackBandwidthLabel_ = new QLabel;
    this->playbackBandwidthLabel_->setProperty("role", "hint");
    playback_info_layout->addWidget(this->playbackFileLabel_);
    playback_info_layout->addWidget(this->playbackBeamformerLabel_);
    playback_info_layout->addWidget(this->playbackSampleRateLabel_);
    playback_info_layout->addWidget(this->playbackBandwidthLabel_);
    playback_info_layout->addStretch(1);
    this->playbackInfoBar_->setVisible(false);
    wave_controls_layout->insertWidget(0, this->playbackInfoBar_);
    this->playbackSlider_ = new QSlider(Qt::Horizontal);
    this->playbackSlider_->setRange(0, 0);
    this->playbackSlider_->setToolTip(
        I18N("拖动定位回放位置;移到已选时间段之外会清除时间段."));
    this->playbackTimeLabel_ = new QLabel(QStringLiteral("00:00.000 / 00:00.000"));
    this->playbackTimeLabel_->setToolTip(I18N("当前回放位置 / 录制总时长."));
    playback_layout->addWidget(this->playbackToggleButton_);
    playback_layout->addWidget(this->playbackMuteButton_);
    playback_layout->addWidget(this->playbackVolumeSlider_);
    playback_layout->addWidget(this->playbackRangeButton_);
    playback_layout->addWidget(this->playbackPanLeftButton_);
    playback_layout->addWidget(this->playbackPanRightButton_);
    playback_layout->addWidget(this->playbackZoomOutButton_);
    playback_layout->addWidget(this->playbackZoomInButton_);
    playback_layout->addWidget(this->playbackSlider_, 1);
    playback_layout->addWidget(this->playbackTimeLabel_);
    this->playbackBar_->setVisible(false);
    wave_controls_layout->addWidget(this->playbackBar_);
    wave_layout->addWidget(wave_controls_card);

    auto *wave_plot_card = new QFrame;
    wave_plot_card->setObjectName(QStringLiteral("plotCard"));
    auto *wave_plot_layout = new QVBoxLayout(wave_plot_card);
    wave_plot_layout->setContentsMargins(6, 6, 6, 6);
    this->waveformWidget_ = new WaveformWidget;
    this->waveformWidget_->setYMode(WaveformWidget::YMode::ZeroCenterAdaptive);
    wave_plot_layout->addWidget(this->waveformWidget_);

    auto *spectrum_card = new QWidget;
    auto *spectrum_layout = new QVBoxLayout(spectrum_card);
    spectrum_layout->setContentsMargins(0, 3, 0, 0);
    spectrum_layout->setSpacing(0);

    this->spectrumTabs_ = new EqualWidthTabWidget;
    this->spectrumTabs_->setObjectName(QStringLiteral("spectrumTabs"));

    auto *spectrum_page = new QWidget;
    spectrum_page->setObjectName(QStringLiteral("tabPage"));
    auto *spectrum_page_layout = new QVBoxLayout(spectrum_page);
    spectrum_page_layout->setContentsMargins(8, 8, 8, 8);
    spectrum_page_layout->setSpacing(6);

    auto *spectrum_control_row = new QHBoxLayout;
    spectrum_control_row->setContentsMargins(0, 0, 0, 0);
    spectrum_control_row->setSpacing(6);
    auto *spectrum_bottom_row = new QHBoxLayout;
    spectrum_bottom_row->setContentsMargins(0, 0, 0, 0);
    spectrum_bottom_row->setSpacing(6);
    spectrum_control_row->addWidget(new QLabel(I18N("窗函数")));
    this->spectrumWindowCombo_ = new RoundedComboBox;
    this->spectrumWindowCombo_->addItem(I18N("矩形"), static_cast<int>(SpectrumWindow::Rectangular));
    this->spectrumWindowCombo_->addItem(I18N("汉宁"), static_cast<int>(SpectrumWindow::Hann));
    this->spectrumWindowCombo_->addItem(I18N("汉明"), static_cast<int>(SpectrumWindow::Hamming));
    this->spectrumWindowCombo_->addItem(I18N("布莱克曼"), static_cast<int>(SpectrumWindow::Blackman));
    this->spectrumWindowCombo_->setCurrentIndex(1);
    this->spectrumWindowCombo_->setToolTip(I18N("频谱分析使用的窗函数."));
    this->spectrumWindowCombo_->setMinimumWidth(100);
    this->spectrumWindowCombo_->setFocusPolicy(Qt::NoFocus);
    spectrum_control_row->addWidget(this->spectrumWindowCombo_);

    this->spectrumCursorsButton_ = MakeButton(I18N("光标"));
    this->spectrumCursorsButton_->setCheckable(true);
    SetButtonIcon(this->spectrumCursorsButton_, QStringLiteral("cursors"), kIconIdle);
    this->spectrumCursorsButton_->setToolTip(
        I18N("显示/隐藏频谱的 A/B 频率光标, 并计算带内功率和 RMS."));
    spectrum_control_row->addWidget(this->spectrumCursorsButton_);
    connect(this->spectrumCursorsButton_, &QPushButton::toggled, this, [this](bool enabled)
            {
                SetButtonAccent(this->spectrumCursorsButton_, enabled);
                SetButtonIcon(this->spectrumCursorsButton_, QStringLiteral("cursors"),
                              enabled ? kIconOnAccent : kIconIdle);
                this->spectrumWidget_->setSpectrumMeasureCursorsVisible(enabled);
            });

    this->spectrumFreqMenuButton_ = MakeButton(I18N("频率范围 ▾"));
    SetButtonIcon(this->spectrumFreqMenuButton_, QStringLiteral("range"), kIconIdle);
    this->spectrumFreqMenuButton_->setToolTip(I18N("设置频谱频率显示范围."));
    spectrum_bottom_row->addWidget(this->spectrumFreqMenuButton_);

    this->spectrumZoomControls_ = new QWidget;
    auto *spectrum_zoom_layout = new QHBoxLayout(this->spectrumZoomControls_);
    spectrum_zoom_layout->setContentsMargins(0, 0, 0, 0);
    spectrum_zoom_layout->setSpacing(6);
    this->spectrumZoomOutButton_ = MakeButton(I18N("缩小"));
    this->spectrumZoomOutButton_->setToolTip(
        I18N("缩小频谱频率范围 (返回上一次放大范围)."));
    this->spectrumResetZoomButton_ = MakeButton(I18N("恢复"));
    this->spectrumResetZoomButton_->setToolTip(I18N("恢复完整频谱频率范围."));
    this->spectrumZoomOutButton_->setEnabled(false);
    this->spectrumResetZoomButton_->setEnabled(false);
    spectrum_zoom_layout->addWidget(this->spectrumZoomOutButton_);
    spectrum_zoom_layout->addWidget(this->spectrumResetZoomButton_);
    this->spectrumZoomControls_->setVisible(false);
    spectrum_bottom_row->addWidget(this->spectrumZoomControls_);

    spectrum_bottom_row->addWidget(new QLabel(I18N("幅度")));
    this->spectrumScaleCombo_ = new RoundedComboBox;
    this->spectrumScaleCombo_->addItem(I18N("线性"), 0);
    this->spectrumScaleCombo_->addItem(I18N("功率 (dB)"), 1);
    this->spectrumScaleCombo_->setToolTip(I18N("频谱纵轴显示为线性幅度或功率 dB."));
    this->spectrumScaleCombo_->setFocusPolicy(Qt::NoFocus);
    this->spectrumScaleCombo_->setMinimumWidth(100);
    this->spectrumScaleCombo_->setMaximumWidth(170);
    this->spectrumScaleCombo_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    spectrum_bottom_row->addWidget(this->spectrumScaleCombo_);
    connect(this->spectrumScaleCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int)
            {
                this->spectrumWidget_->setSpectrumPowerMode(
                    this->spectrumScaleCombo_->currentData().toInt() != 0);
                this->updateSpectrum();
            });

    auto *spectrum_freq_content = new QWidget;
    auto *spectrum_freq_layout = new QHBoxLayout(spectrum_freq_content);
    spectrum_freq_layout->setContentsMargins(0, 0, 0, 0);
    spectrum_freq_layout->setSpacing(6);
    spectrum_freq_layout->addWidget(new QLabel(I18N("最低")));
    this->spectrumFreqMinSpin_ = new QDoubleSpinBox;
    this->spectrumFreqMinSpin_->setRange(0.0, 1000000.0);
    this->spectrumFreqMinSpin_->setDecimals(0);
    this->spectrumFreqMinSpin_->setSuffix(QStringLiteral(" Hz"));
    this->spectrumFreqMinSpin_->setMinimumWidth(100);
    this->spectrumFreqMinSpin_->setMaximumWidth(160);
    this->spectrumFreqMinSpin_->setValue(0.0);
    this->spectrumFreqMinSpin_->setToolTip(I18N("频谱显示与导出的最低频率."));
    spectrum_freq_layout->addWidget(this->spectrumFreqMinSpin_);
    spectrum_freq_layout->addWidget(new QLabel(QStringLiteral("–")));
    spectrum_freq_layout->addWidget(new QLabel(I18N("最高")));
    this->spectrumFreqMaxSpin_ = new QDoubleSpinBox;
    this->spectrumFreqMaxSpin_->setRange(0.0, 1000000.0);
    this->spectrumFreqMaxSpin_->setDecimals(0);
    this->spectrumFreqMaxSpin_->setSuffix(QStringLiteral(" Hz"));
    this->spectrumFreqMaxSpin_->setMinimumWidth(100);
    this->spectrumFreqMaxSpin_->setMaximumWidth(160);
    this->spectrumFreqMaxSpin_->setValue(
        std::max(1.0, this->algorithmValues_.upperFrequency));
    this->spectrumFreqMaxSpin_->setToolTip(I18N("频谱显示与导出的最高频率."));
    spectrum_freq_layout->addWidget(this->spectrumFreqMaxSpin_);
    this->spectrumFreqApplyButton_ = MakeButton(I18N("应用"));
    this->spectrumFreqApplyButton_->setProperty("accent", true);
    SetButtonIcon(this->spectrumFreqApplyButton_, QStringLiteral("apply"), kIconOnAccent);
    this->spectrumFreqApplyButton_->setToolTip(I18N("应用频谱频率显示范围."));
    spectrum_freq_layout->addWidget(this->spectrumFreqApplyButton_);
    auto *spectrum_freq_popup = MakeControlPopup(this, spectrum_freq_content);
    connect(this->spectrumFreqMenuButton_, &QPushButton::clicked, this,
            [this, spectrum_freq_popup]()
            {
                const double rate = this->playbackActive_ && this->playbackSampleRateHz_ > 0.0
                                        ? this->playbackSampleRateHz_
                                        : this->currentSampleRateHz();
                if (rate > 0.0)
                {
                    this->spectrumFreqMaxSpin_->setMaximum(rate / 2.0);
                    if (this->spectrumFreqMaxSpin_->value() > rate / 2.0)
                        this->spectrumFreqMaxSpin_->setValue(rate / 2.0);
                }
                ShowControlPopup(this->spectrumFreqMenuButton_, spectrum_freq_popup);
            });
    connect(this->spectrumFreqApplyButton_, &QPushButton::clicked,
            spectrum_freq_popup, &QWidget::hide);

    this->spectrumPlaybackControls_ = new QWidget;
    auto *spectrum_playback_layout = new QHBoxLayout(this->spectrumPlaybackControls_);
    spectrum_playback_layout->setContentsMargins(0, 0, 0, 0);
    spectrum_playback_layout->setSpacing(6);
    this->spectrumResampleMenuButton_ = MakeButton(I18N("重采样 ▾"));
    SetButtonIcon(this->spectrumResampleMenuButton_, QStringLiteral("resample"), kIconIdle);
    this->spectrumResampleMenuButton_->setToolTip(I18N("设置频谱分析重采样."));
    spectrum_playback_layout->addWidget(this->spectrumResampleMenuButton_);
    auto *spectrum_resample_content = new QWidget;
    auto *spectrum_resample_layout = new QVBoxLayout(spectrum_resample_content);
    spectrum_resample_layout->setContentsMargins(0, 0, 0, 0);
    spectrum_resample_layout->setSpacing(6);
    this->spectrumResampleButton_ = MakeButton(I18N("开启重采样"));
    this->spectrumResampleButton_->setCheckable(true);
    this->spectrumResampleButton_->setToolTip(I18N("开启后按指定频率重采样频谱分析数据."));
    spectrum_resample_layout->addWidget(this->spectrumResampleButton_);
    auto *resample_rate_row = new QHBoxLayout;
    resample_rate_row->setContentsMargins(0, 0, 0, 0);
    resample_rate_row->setSpacing(6);
    resample_rate_row->addWidget(new QLabel(I18N("重采样频率")));
    this->spectrumResampleSpin_ = new QDoubleSpinBox;
    this->spectrumResampleSpin_->setRange(1.0, 1000000.0);
    this->spectrumResampleSpin_->setDecimals(0);
    this->spectrumResampleSpin_->setSuffix(QStringLiteral(" Hz"));
    this->spectrumResampleSpin_->setValue(50000.0);
    this->spectrumResampleSpin_->setMinimumWidth(110);
    this->spectrumResampleSpin_->setMaximumWidth(170);
    this->spectrumResampleSpin_->setEnabled(false);
    this->spectrumResampleSpin_->setToolTip(I18N("重采样后的分析采样率; 未开启时使用原始 fs."));
    resample_rate_row->addWidget(this->spectrumResampleSpin_);
    this->spectrumResampleApplyButton_ = MakeButton(I18N("应用"));
    this->spectrumResampleApplyButton_->setProperty("accent", true);
    SetButtonIcon(this->spectrumResampleApplyButton_, QStringLiteral("apply"), kIconOnAccent);
    this->spectrumResampleApplyButton_->setEnabled(false);
    this->spectrumResampleApplyButton_->setToolTip(
        I18N("按当前重采样频率重新计算频谱; 不修改回放波形."));
    resample_rate_row->addWidget(this->spectrumResampleApplyButton_);
    resample_rate_row->addStretch(1);
    spectrum_resample_layout->addLayout(resample_rate_row);
    auto *spectrum_resample_popup = MakeControlPopup(this, spectrum_resample_content);
    connect(this->spectrumResampleMenuButton_, &QPushButton::clicked, this,
            [this, spectrum_resample_popup]()
            {
                const double fs = this->playbackSampleRateHz_ > 0.0
                                      ? this->playbackSampleRateHz_
                                      : this->currentSampleRateHz();
                if (fs > 0.0)
                {
                    this->spectrumResampleSpin_->setMaximum(fs);
                    if (this->spectrumResampleSpin_->value() > fs)
                        this->spectrumResampleSpin_->setValue(fs);
                }
                ShowControlPopup(this->spectrumResampleMenuButton_, spectrum_resample_popup);
            });
    connect(this->spectrumResampleApplyButton_, &QPushButton::clicked,
            spectrum_resample_popup, &QWidget::hide);
    auto *spectrum_export_button = MakeButton(I18N("导出 CSV..."));
    spectrum_export_button->setToolTip(
        I18N("将当前频谱导出为 CSV; 使用重采样时导出重采样后的结果."));
    spectrum_bottom_row->addWidget(spectrum_export_button);
    spectrum_bottom_row->addStretch(1);
    spectrum_control_row->addWidget(this->spectrumPlaybackControls_);
    spectrum_control_row->addStretch(1);
    this->spectrumExpandButton_ = MakeButton(I18N("展开"));
    this->spectrumExpandButton_->setCheckable(true);
    this->spectrumExpandButton_->setToolTip(I18N("展开频谱到整个波形区域的高度."));
    spectrum_control_row->addWidget(this->spectrumExpandButton_);
    connect(this->spectrumExpandButton_, &QPushButton::toggled,
            this, &MainWindow::setSpectrumPlotExpanded);
    this->spectrumPlaybackControls_->setVisible(false);

    this->spectrumWidget_ = new SpectrumWidget;
    this->spectrumWidget_->setToolTip(
        I18N("回放时在频谱上拖动可放大频率区间, 双击恢复完整频率范围."));
    spectrum_page_layout->addLayout(spectrum_control_row);
    spectrum_page_layout->addLayout(spectrum_bottom_row);
    spectrum_page_layout->addWidget(this->spectrumWidget_, 1);
    this->spectrumTabs_->addTab(spectrum_page, I18N("频谱"));

    auto *stft_page = new QWidget;
    stft_page->setObjectName(QStringLiteral("tabPage"));
    auto *stft_page_layout = new QVBoxLayout(stft_page);
    stft_page_layout->setContentsMargins(8, 8, 8, 8);
    stft_page_layout->setSpacing(6);

    auto *stft_top_row = new QHBoxLayout;
    stft_top_row->setContentsMargins(0, 0, 0, 0);
    stft_top_row->setSpacing(6);
    stft_top_row->addWidget(new QLabel(I18N("窗函数")));
    this->stftWindowCombo_ = new RoundedComboBox;
    this->stftWindowCombo_->addItem(I18N("矩形"), static_cast<int>(SpectrumWindow::Rectangular));
    this->stftWindowCombo_->addItem(I18N("汉宁"), static_cast<int>(SpectrumWindow::Hann));
    this->stftWindowCombo_->addItem(I18N("汉明"), static_cast<int>(SpectrumWindow::Hamming));
    this->stftWindowCombo_->addItem(I18N("布莱克曼"), static_cast<int>(SpectrumWindow::Blackman));
    this->stftWindowCombo_->setCurrentIndex(1);
    this->stftWindowCombo_->setToolTip(I18N("STFT 使用的窗函数."));
    this->stftWindowCombo_->setMinimumWidth(100);
    this->stftWindowCombo_->setFocusPolicy(Qt::NoFocus);
    stft_top_row->addWidget(this->stftWindowCombo_);

    stft_top_row->addWidget(new QLabel(I18N("显示模式")));
    this->stftPowerCombo_ = new RoundedComboBox;
    this->stftPowerCombo_->addItem(I18N("功率 (dB)"), 1);
    this->stftPowerCombo_->addItem(I18N("线性"), 0);
    this->stftPowerCombo_->setCurrentIndex(0);
    this->stftPowerCombo_->setToolTip(I18N("STFT 幅度显示模式."));
    this->stftPowerCombo_->setFocusPolicy(Qt::NoFocus);
    stft_top_row->addWidget(this->stftPowerCombo_);

    stft_top_row->addWidget(new QLabel(I18N("重叠")));
    this->stftOverlapCombo_ = new RoundedComboBox;
    this->stftOverlapCombo_->addItem(QStringLiteral("0%"), 0);
    this->stftOverlapCombo_->addItem(QStringLiteral("25%"), 25);
    this->stftOverlapCombo_->addItem(QStringLiteral("50%"), 50);
    this->stftOverlapCombo_->addItem(QStringLiteral("75%"), 75);
    this->stftOverlapCombo_->setCurrentIndex(2);
    this->stftOverlapCombo_->setToolTip(
        I18N("STFT 帧重叠比例; 帧移 = 窗长 × (1 - 重叠率)."));
    this->stftOverlapCombo_->setFocusPolicy(Qt::NoFocus);
    stft_top_row->addWidget(this->stftOverlapCombo_);
    connect(this->stftOverlapCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int)
            {
                const int overlap = this->stftOverlapCombo_->currentData().toInt();
                this->stftWidget_->setStftOverlap(overlap / 100.0);
                this->updateStftIntervalLimit();
                this->updateSpectrum();
            });
    stft_top_row->addStretch(1);
    this->stftExpandButton_ = MakeButton(I18N("展开"));
    this->stftExpandButton_->setCheckable(true);
    this->stftExpandButton_->setToolTip(I18N("展开时频图到整个波形区域的高度."));
    stft_top_row->addWidget(this->stftExpandButton_);
    connect(this->stftExpandButton_, &QPushButton::toggled,
            this, &MainWindow::setSpectrumPlotExpanded);

    auto *stft_bottom_row = new QHBoxLayout;
    stft_bottom_row->setContentsMargins(0, 0, 0, 0);
    stft_bottom_row->setSpacing(6);

    this->stftFreqMenuButton_ = MakeButton(I18N("频率范围 ▾"));
    SetButtonIcon(this->stftFreqMenuButton_, QStringLiteral("range"), kIconIdle);
    this->stftFreqMenuButton_->setToolTip(I18N("设置时频图频率显示范围."));
    stft_bottom_row->addWidget(this->stftFreqMenuButton_);
    auto *stft_freq_content = new QWidget;
    auto *stft_freq_layout = new QHBoxLayout(stft_freq_content);
    stft_freq_layout->setContentsMargins(0, 0, 0, 0);
    stft_freq_layout->setSpacing(6);
    stft_freq_layout->addWidget(new QLabel(I18N("最低")));
    this->stftFreqMinSpin_ = new QDoubleSpinBox;
    this->stftFreqMinSpin_->setRange(0.0, 1000000.0);
    this->stftFreqMinSpin_->setDecimals(0);
    this->stftFreqMinSpin_->setSuffix(QStringLiteral(" Hz"));
    this->stftFreqMinSpin_->setMinimumWidth(100);
    this->stftFreqMinSpin_->setMaximumWidth(160);
    this->stftFreqMinSpin_->setValue(0.0);
    this->stftFreqMinSpin_->setToolTip(I18N("时频图显示与导出的最低频率."));
    stft_freq_layout->addWidget(this->stftFreqMinSpin_);
    stft_freq_layout->addWidget(new QLabel(QStringLiteral("–")));
    stft_freq_layout->addWidget(new QLabel(I18N("最高")));
    this->stftFreqMaxSpin_ = new QDoubleSpinBox;
    this->stftFreqMaxSpin_->setRange(0.0, 1000000.0);
    this->stftFreqMaxSpin_->setDecimals(0);
    this->stftFreqMaxSpin_->setSuffix(QStringLiteral(" Hz"));
    this->stftFreqMaxSpin_->setMinimumWidth(100);
    this->stftFreqMaxSpin_->setMaximumWidth(160);
    this->stftFreqMaxSpin_->setValue(
        std::max(1.0, this->algorithmValues_.upperFrequency));
    this->stftFreqMaxSpin_->setToolTip(I18N("时频图显示与导出的最高频率."));
    stft_freq_layout->addWidget(this->stftFreqMaxSpin_);
    this->stftFreqApplyButton_ = MakeButton(I18N("应用"));
    this->stftFreqApplyButton_->setProperty("accent", true);
    SetButtonIcon(this->stftFreqApplyButton_, QStringLiteral("apply"), kIconOnAccent);
    this->stftFreqApplyButton_->setToolTip(I18N("应用时频图频率显示范围."));
    stft_freq_layout->addWidget(this->stftFreqApplyButton_);
    auto *stft_freq_popup = MakeControlPopup(this, stft_freq_content);
    connect(this->stftFreqMenuButton_, &QPushButton::clicked, this,
            [this, stft_freq_popup]()
            {
                const double rate = this->playbackSampleRateHz_ > 0.0
                                        ? this->playbackSampleRateHz_
                                        : this->currentSampleRateHz();
                if (rate > 0.0)
                {
                    this->stftFreqMaxSpin_->setMaximum(rate / 2.0);
                    if (this->stftFreqMaxSpin_->value() > rate / 2.0)
                        this->stftFreqMaxSpin_->setValue(rate / 2.0);
                }
                ShowControlPopup(this->stftFreqMenuButton_, stft_freq_popup);
            });
    connect(this->stftFreqApplyButton_, &QPushButton::clicked,
            stft_freq_popup, &QWidget::hide);

    this->stftIntervalMenuButton_ = MakeButton(I18N("窗长 ▾"));
    SetButtonIcon(this->stftIntervalMenuButton_, QStringLiteral("interval"), kIconIdle);
    this->stftIntervalMenuButton_->setToolTip(I18N("设置 STFT 窗口长度."));
    stft_bottom_row->addWidget(this->stftIntervalMenuButton_);
    auto *stft_interval_content = new QWidget;
    auto *stft_interval_layout = new QHBoxLayout(stft_interval_content);
    stft_interval_layout->setContentsMargins(0, 0, 0, 0);
    stft_interval_layout->setSpacing(6);
    this->stftIntervalLabel_ = new QLabel(I18N("窗长"));
    stft_interval_layout->addWidget(this->stftIntervalLabel_);
    this->stftIntervalSpin_ = new QSpinBox;
    this->stftIntervalSpin_->setRange(1, 1000);
    this->stftIntervalSpin_->setValue(20);
    this->stftIntervalSpin_->setSuffix(QStringLiteral(" ms"));
    this->stftIntervalSpin_->setMinimumWidth(90);
    this->stftIntervalSpin_->setToolTip(I18N("STFT 窗口长度; 帧移 = 窗长 × (1 - 重叠率)."));
    stft_interval_layout->addWidget(this->stftIntervalSpin_);
    this->stftApplyButton_ = MakeButton(I18N("应用"));
    this->stftApplyButton_->setProperty("accent", true);
    SetButtonIcon(this->stftApplyButton_, QStringLiteral("apply"), kIconOnAccent);
    this->stftApplyButton_->setToolTip(I18N("应用 STFT 窗长并重新计算."));
    stft_interval_layout->addWidget(this->stftApplyButton_);
    auto *stft_interval_popup = MakeControlPopup(this, stft_interval_content);
    connect(this->stftIntervalMenuButton_, &QPushButton::clicked, this,
            [this, stft_interval_popup]()
            { ShowControlPopup(this->stftIntervalMenuButton_, stft_interval_popup); });
    connect(this->stftApplyButton_, &QPushButton::clicked,
            stft_interval_popup, &QWidget::hide);

    this->stftCursorsButton_ = MakeButton(I18N("光标"));
    this->stftCursorsButton_->setCheckable(true);
    SetButtonIcon(this->stftCursorsButton_, QStringLiteral("cursors"), kIconIdle);
    this->stftCursorsButton_->setToolTip(I18N("显示/隐藏 STFT 的 A/B 测量光标."));
    stft_bottom_row->addWidget(this->stftCursorsButton_);

    auto *stft_export_csv_button = MakeButton(I18N("导出 CSV..."));
    stft_export_csv_button->setToolTip(
        I18N("将当前时频图的时间、频率、幅度和 dB 数据导出为 CSV."));
    stft_bottom_row->addWidget(stft_export_csv_button);
    auto *stft_export_button = MakeButton(I18N("导出 PNG..."));
    stft_export_button->setToolTip(
        I18N("将当前时频图导出为 PNG; 图片包含时间轴、频率轴及单位."));
    stft_bottom_row->addWidget(stft_export_button);
    stft_bottom_row->addStretch(1);
    this->stftWidget_ = new SpectrumWidget;
    this->stftWidget_->setDisplayMode(SpectrumDisplayMode::Stft);
    const double initial_frequency_max =
        std::max(1.0, this->algorithmValues_.upperFrequency);
    this->spectrumWidget_->setFrequencyRange(0.0, initial_frequency_max);
    this->stftWidget_->setFrequencyRange(0.0, initial_frequency_max);
    stft_page_layout->addLayout(stft_top_row);
    stft_page_layout->addLayout(stft_bottom_row);
    stft_page_layout->addWidget(this->stftWidget_, 1);
    this->spectrumTabs_->addTab(stft_page, QStringLiteral("STFT"));
    this->spectrumTabs_->setTabToolTip(1,
        I18N("STFT 使用当前波形窗口数据, 不受重采样影响."));
    spectrum_layout->addWidget(this->spectrumTabs_);
    spectrum_card->setVisible(false);
    this->spectrumCard_ = spectrum_card;

    this->wavePlotSplitter_ = new QSplitter(Qt::Vertical);
    this->wavePlotSplitter_->setHandleWidth(2);
    this->wavePlotSplitter_->addWidget(wave_plot_card);
    this->wavePlotSplitter_->addWidget(spectrum_card);
    this->wavePlotSplitter_->setStretchFactor(0, 3);
    this->wavePlotSplitter_->setStretchFactor(1, 2);
    wave_layout->addWidget(this->wavePlotSplitter_, 1);
    this->tabs_->addTab(wave_page, I18N("输出波形"));

    auto *heat_page = new QWidget;
    heat_page->setObjectName(QStringLiteral("tabPage"));
    auto *heat_layout = new QVBoxLayout(heat_page);
    heat_layout->setContentsMargins(6, 6, 6, 6);
    heat_layout->setSpacing(6);
    auto *heat_controls_card = new QFrame;
    heat_controls_card->setObjectName(QStringLiteral("surfaceCard"));
    auto *heat_controls_layout = new QVBoxLayout(heat_controls_card);
    heat_controls_layout->setContentsMargins(8, 6, 8, 6);
    heat_controls_layout->setSpacing(6);
    auto *heat_toolbar = new QHBoxLayout;
    auto *mode_label = new QLabel(I18N("显示模式"));
    this->scanModeCombo_ = new RoundedComboBox;
    this->scanModeCombo_->addItems({I18N("SPL"), I18N("声压")});
    this->scanModeCombo_->setToolTip(
        I18N("服务器发送的是带限 dB SPL; SPL 模式显示 dB SPL, "
             "声压模式按 p = 20 µPa × 10^(SPL/20) 显示 (Pa)."));
    this->scanModeCombo_->setFocusPolicy(Qt::NoFocus);
    this->scanModeCombo_->setStyleSheet(QStringLiteral(
        "QComboBox { border: 1px solid palette(mid); }"
        "QComboBox:focus { border: 1px solid palette(mid); }"));
    mode_label->setToolTip(this->scanModeCombo_->toolTip());
    this->threeDButton_ = MakeButton(I18N("三维"));
    this->threeDButton_->setCheckable(true);
    this->threeDButton_->setToolTip(
        I18N("三维半球显示开关; 开启后左键拖动旋转, 右键拖动平移, 滚轮缩放."));
    this->rawDataButton_ = MakeButton(I18N("原始数据"));
    this->rawDataButton_->setCheckable(true);
    this->rawDataButton_->setToolTip(
        I18N("显示/隐藏原始采样点; 开启时使用浅插值显示网格并覆盖整个圆."));
    this->inferenceToggleButton_ = MakeButton(I18N("推理"));
    this->inferenceToggleButton_->setCheckable(true);
    this->inferenceToggleButton_->setToolTip(I18N("显示/隐藏右侧推理结果."));
    heat_toolbar->addWidget(mode_label);
    heat_toolbar->addWidget(this->scanModeCombo_);
    heat_toolbar->addWidget(this->threeDButton_);
    heat_toolbar->addWidget(this->rawDataButton_);
    heat_toolbar->addWidget(this->inferenceToggleButton_);
    heat_toolbar->addStretch(1);
    this->scanRateLabel_ = MakeHint(I18N("扫描帧率: -"));
    this->scanRateLabel_->setToolTip(
        I18N("最近一次统计窗口内实际收到的 SCAN_DATA 帧频率."));
    heat_toolbar->addWidget(this->scanRateLabel_);

    this->scanPlaybackBar_ = new QWidget;
    auto *scan_playback_layout = new QHBoxLayout(this->scanPlaybackBar_);
    scan_playback_layout->setContentsMargins(0, 0, 0, 0);
    this->scanPlaybackToggleButton_ = MakeButton(QString());
    this->scanPlaybackToggleButton_->setProperty("accent", true);
    this->scanPlaybackToggleButton_->setProperty("compact", true);
    this->scanPlaybackToggleButton_->setFixedSize(32, 26);
    SetPlaybackPlayPauseIcon(this->scanPlaybackToggleButton_, false);
    this->scanPlaybackToggleButton_->setToolTip(I18N("播放/暂停扫描录制."));
    this->scanPlaybackCloseButton_ = MakeButton(I18N("退出回放"));
    this->scanPlaybackCloseButton_->setToolTip(I18N("退出扫描回放,返回实时扫描."));
    this->scanExportCsvButton_ = MakeButton(I18N("导出 CSV..."));
    this->scanExportCsvButton_->setToolTip(
        I18N("导出当前显示帧的 alt,az,SPL(dB) 三列 CSV."));
    this->scanPlaybackInfoBar_ = new QFrame;
    this->scanPlaybackInfoBar_->setObjectName(QStringLiteral("playbackInfoBar"));
    auto *scan_info_layout = new QHBoxLayout(this->scanPlaybackInfoBar_);
    scan_info_layout->setContentsMargins(10, 5, 10, 5);
    scan_info_layout->setSpacing(18);
    this->scanPlaybackFileLabel_ = new QLabel;
    this->scanPlaybackFileLabel_->setMinimumWidth(0);
    this->scanPlaybackFileLabel_->setToolTip(I18N("当前打开的 .escn 扫描录制文件."));
    this->scanPlaybackBeamformerLabel_ = new QLabel;
    this->scanPlaybackBeamformerLabel_->setProperty("role", "hint");
    this->scanPlaybackBeamformerLabel_->setToolTip(
        I18N("录制文件中标注的波束形成器; 旧版本文件缺少该字段时显示为未知."));
    this->scanPlaybackSampleRateLabel_ = new QLabel;
    this->scanPlaybackSampleRateLabel_->setProperty("role", "hint");
    this->scanPlaybackSampleRateLabel_->setToolTip(I18N("录制文件的实际采样率."));
    this->scanPlaybackBandwidthLabel_ = new QLabel;
    this->scanPlaybackBandwidthLabel_->setProperty("role", "hint");
    scan_info_layout->addWidget(this->scanPlaybackFileLabel_);
    scan_info_layout->addWidget(this->scanPlaybackBeamformerLabel_);
    scan_info_layout->addWidget(this->scanPlaybackSampleRateLabel_);
    scan_info_layout->addWidget(this->scanPlaybackBandwidthLabel_);
    scan_info_layout->addStretch(1);
    this->scanPlaybackInfoBar_->setVisible(false);
    this->scanPlaybackSlider_ = new QSlider(Qt::Horizontal);
    this->scanPlaybackSlider_->setRange(0, 0);
    this->scanPlaybackSlider_->setToolTip(I18N("拖动定位扫描录制帧."));
    this->scanPlaybackTimeLabel_ = new QLabel(I18N("帧 0/0"));
    this->scanPlaybackTimeLabel_->setToolTip(I18N("当前扫描帧 / 总帧数及相对录制时间."));
    scan_playback_layout->addWidget(this->scanPlaybackToggleButton_);
    scan_playback_layout->addWidget(this->scanPlaybackCloseButton_);
    scan_playback_layout->addWidget(this->scanExportCsvButton_);
    scan_playback_layout->addWidget(this->scanPlaybackSlider_, 1);
    scan_playback_layout->addWidget(this->scanPlaybackTimeLabel_);
    this->scanPlaybackBar_->setVisible(false);

    this->hemisphereWidget_ = new HemisphereWidget;
    this->hemisphereWidget_->setResolution(this->config_.heatmapResolution);
    this->inferenceBarWidget_ = new InferenceBarWidget;
    this->scanHintLabel_ = MakeHint(I18N(
        "鼠标悬停查看 alt/az/SPL 或声压; 双击可将位置填入波束指向. 推理结果可通过工具栏的“推理”开关显示."));
    const bool scan_raw_data =
        QSettings().value(QStringLiteral("scan/rawData"), false).toBool();
    this->rawDataButton_->setChecked(scan_raw_data);
    SetButtonAccent(this->rawDataButton_, scan_raw_data);
    this->hemisphereWidget_->setShowRawData(scan_raw_data);
    this->threeDButton_->setChecked(
        QSettings().value(QStringLiteral("scan/threeD"), false).toBool());
    this->updateThreeDView(this->threeDButton_->isChecked());

    auto *inference_scroll = new QScrollArea;
    inference_scroll->setWidgetResizable(true);
    inference_scroll->setFrameShape(QFrame::NoFrame);
    inference_scroll->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    inference_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    inference_scroll->setWidget(this->inferenceBarWidget_);
    auto *inference_panel = new QWidget;
    auto *inference_panel_layout = new QVBoxLayout(inference_panel);
    inference_panel_layout->setContentsMargins(0, 0, 0, 0);
    inference_panel_layout->addWidget(inference_scroll, 1);

    /* Keep both data panels starting at the same vertical position. */
    heat_controls_layout->addWidget(this->scanPlaybackInfoBar_);
    heat_controls_layout->addLayout(heat_toolbar);
    heat_controls_layout->addWidget(this->scanPlaybackBar_);
    heat_layout->addWidget(heat_controls_card);

    auto *hemisphere_card = new QFrame;
    hemisphere_card->setObjectName(QStringLiteral("plotCard"));
    auto *hemisphere_layout = new QVBoxLayout(hemisphere_card);
    hemisphere_layout->setContentsMargins(6, 6, 6, 6);
    hemisphere_layout->addWidget(this->hemisphereWidget_);

    this->inferenceCard_ = new QFrame;
    this->inferenceCard_->setObjectName(QStringLiteral("plotCard"));
    auto *inference_card_layout = new QVBoxLayout(this->inferenceCard_);
    inference_card_layout->setContentsMargins(6, 6, 6, 6);
    inference_card_layout->addWidget(inference_panel);

    auto *content_splitter = new QSplitter(Qt::Horizontal);
    content_splitter->setHandleWidth(2);
    content_splitter->addWidget(hemisphere_card);
    content_splitter->addWidget(this->inferenceCard_);
    content_splitter->setStretchFactor(0, 3);
    this->inferenceCard_->setVisible(false);
    content_splitter->setStretchFactor(1, 1);
    content_splitter->setSizes({750, 250});
    heat_layout->addWidget(content_splitter, 1);

    heat_layout->addWidget(this->scanHintLabel_);
    this->tabs_->addTab(heat_page, I18N("空间扫描"));

    auto *status_panel = new PanelCard(I18N("系统状态"));
    status_panel->setCollapsible(true);
    auto *status_grid = new QGridLayout;
    status_grid->setContentsMargins(0, 0, 0, 0);
    status_grid->setHorizontalSpacing(18);
    status_grid->setVerticalSpacing(6);
    this->runningLabel_ = new QLabel(I18N("运行: 否"));
    this->inferenceLabel_ = new QLabel(I18N("推理: 未就绪"));
    this->faultLabel_ = new QLabel(I18N("故障ID: -"));
    this->protocolLabel_ = new QLabel(I18N("协议版本: 1"));
    this->diskStatusLabel_ = new QLabel(I18N("磁盘: 正在检查..."));
    this->diskStatusLabel_->setWordWrap(true);
    this->scanStatusLabel_ = new QLabel(I18N("扫描: 未开启"));
    this->dataStatusLabel_ = new QLabel(I18N("接收: 0.0 fps | 字节 0"));
    this->dataStatusLabel_->setWordWrap(true);
    this->saveStatusLabel_ = new QLabel(I18N("后台保存: 无"));
    this->saveStatusLabel_->setWordWrap(true);
    this->saveStatusLabel_->setToolTip(
        I18N("停止录制后文件收尾在后台线程完成; 这里显示尚未写完的帧数."));
    status_grid->addWidget(this->runningLabel_, 0, 0);
    status_grid->addWidget(this->inferenceLabel_, 0, 1);
    status_grid->addWidget(this->faultLabel_, 1, 0);
    status_grid->addWidget(this->scanStatusLabel_, 1, 1);
    status_grid->addWidget(this->protocolLabel_, 2, 0, 1, 2);
    status_grid->addWidget(this->diskStatusLabel_, 3, 0, 1, 2);
    status_grid->addWidget(this->dataStatusLabel_, 4, 0, 1, 2);
    status_grid->addWidget(this->saveStatusLabel_, 5, 0, 1, 2);
    status_grid->addWidget(this->connectionLabel_, 6, 0, 1, 2);
    status_grid->addWidget(this->serverInfoLabel_, 7, 0, 1, 2);
    status_panel->contentLayout()->addWidget(MakeHint(I18N("运行状态")));
    status_panel->contentLayout()->addLayout(status_grid);
    status_panel->contentLayout()->addWidget(MakeHint(I18N("日志")));

    this->logView_ = new QPlainTextEdit;
    this->logView_->setObjectName(QStringLiteral("logView"));
    this->logView_->setReadOnly(true);
    this->logView_->setMaximumBlockCount(5000);
    this->logView_->setLineWrapMode(QPlainTextEdit::NoWrap);
    QFont log_font = QApplication::font();
    log_font.setPointSize(9);
    this->logView_->setFont(log_font);
    this->logView_->document()->setDocumentMargin(0);
    this->logView_->setMinimumHeight(140);
    this->logView_->setMaximumHeight(240);
    status_panel->contentLayout()->addWidget(this->logView_);
    status_panel->setCollapsed(true);

    auto *left_column = new QWidget;
    auto *left_column_layout = new QVBoxLayout(left_column);
    left_column_layout->setContentsMargins(0, 0, 0, 0);
    left_column_layout->setSpacing(8);
    left_column_layout->addWidget(scroll, 1);
    left_column_layout->addWidget(status_panel);
    left_column->setMinimumWidth(300);
    left_column->setMaximumWidth(380);

    this->tabs_->setObjectName(QStringLiteral("mainTabs"));

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->setHandleWidth(2);
    splitter->addWidget(left_column);
    splitter->addWidget(this->tabs_);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({340, 880});
    central_layout->addWidget(splitter, 1);
    this->setCentralWidget(central);

    connect(this->boardButton_, &QPushButton::clicked, this, &MainWindow::onConnectionButtonClicked);
    connect(this->restartServerButton_, &QPushButton::clicked, this, &MainWindow::onRestartServer);
    connect(this->moreAlgorithmButton_, &QPushButton::clicked, this, [this]()
            { this->showSettings(1); });
    connect(this->applyParametersButton_, &QPushButton::clicked, this, &MainWindow::onApplyAlgorithmFromMain);
    connect(this->applyBeamformerButton_, &QPushButton::clicked, this, &MainWindow::onApplyBeamformer);
    connect(this->startButton_, &QPushButton::clicked, this, &MainWindow::onRunButtonClicked);
    connect(this->resetButton_, &QPushButton::clicked, this, &MainWindow::onReset);
    connect(this->applyRedirectButton_, &QPushButton::clicked, this, &MainWindow::onApplyRedirect);
    connect(this->scanToggleButton_, &QAbstractButton::clicked, this, &MainWindow::onScanToggleClicked);
    connect(this->scanRecordButton_, &QPushButton::clicked, this, &MainWindow::onScanRecordClicked);
    connect(this->scanOpenPlaybackButton_, &QPushButton::clicked, this, &MainWindow::onOpenScanPlayback);
    connect(this->scanExportCsvButton_, &QPushButton::clicked, this, &MainWindow::onExportScanCsv);
    connect(this->scanPlaybackToggleButton_, &QPushButton::clicked, this, &MainWindow::onScanPlaybackToggle);
    connect(this->scanPlaybackCloseButton_, &QPushButton::clicked, this, &MainWindow::onScanPlaybackClose);
    connect(this->scanPlaybackSlider_, &QSlider::valueChanged, this, &MainWindow::onScanPlaybackSliderMoved);
    connect(this->scanModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onScanModeChanged);
    connect(this->threeDButton_, &QPushButton::toggled, this, &MainWindow::updateThreeDView);
    connect(this->rawDataButton_, &QPushButton::toggled, this, [this](bool enabled)
            {
                SetButtonAccent(this->rawDataButton_, enabled);
                if (this->hemisphereWidget_ != nullptr)
                    this->hemisphereWidget_->setShowRawData(enabled);
                QSettings().setValue(QStringLiteral("scan/rawData"), enabled);
            });
    connect(this->inferenceToggleButton_, &QPushButton::toggled, this, [this](bool enabled)
            {
                SetButtonAccent(this->inferenceToggleButton_, enabled);
                if (this->inferenceCard_ != nullptr)
                    this->inferenceCard_->setVisible(enabled);
            });
    connect(this->scanPlaybackSlider_, &QSlider::sliderPressed, this, [this]()
            { this->pauseScanPlayback(); });
    this->mutualExclusionTimer_ = new QTimer(this);
    this->mutualExclusionTimer_->setSingleShot(true);
    this->mutualExclusionTimer_->setInterval(kMutualExclusionDelayMs);
    connect(this->mutualExclusionTimer_, &QTimer::timeout, this, [this]()
            {
                if (this->tabs_ != nullptr)
                    this->applyMutualExclusionForTab(this->tabs_->currentIndex());
            });
    connect(this->tabs_, &QTabWidget::currentChanged, this, [this](int index)
            {
                this->updateLeftPanelsForTab(index);
                this->scheduleMutualExclusion(index);
            });
    this->mutualExclusionStableTab_ = this->tabs_->currentIndex();
    this->updateLeftPanelsForTab(this->tabs_->currentIndex());
    connect(this->recordButton_, &QPushButton::clicked, this, &MainWindow::onRecordClicked);
    connect(this->openPlaybackButton_, &QPushButton::clicked, this, &MainWindow::onOpenPlayback);
    connect(this->playbackToggleButton_, &QPushButton::clicked, this, &MainWindow::onPlaybackToggle);
    connect(this->playbackMuteButton_, &QPushButton::toggled, this, [this](bool muted)
            {
                this->playbackMuted_ = muted;
                SetPlaybackMuteIcon(this->playbackMuteButton_, muted);
                this->playbackMuteButton_->setToolTip(
                    muted ? I18N("取消静音") : I18N("静音"));
                QSettings().setValue(QStringLiteral("playback/muted"), muted);
                if (this->audioPlayer_ != nullptr)
                    this->audioPlayer_->setVolume(this->effectivePlaybackVolume());
                if (!this->playbackPlaying_)
                    return;
                if (this->effectivePlaybackVolume() <= 0.0)
                    this->stopPlaybackAudio();
                else if (this->audioPlayer_ == nullptr || !this->audioPlayer_->isActive())
                    this->startPlaybackAudio();
            });
    connect(this->playbackVolumeSlider_, &QSlider::valueChanged, this, [this](int value)
            {
                this->playbackVolumePercent_ = value;
                QSettings().setValue(QStringLiteral("playback/volume"), value);
                this->playbackVolumeSlider_->setToolTip(I18N("回放音量: %1%").arg(value));
                if (this->audioPlayer_ != nullptr)
                    this->audioPlayer_->setVolume(this->effectivePlaybackVolume());
                if (!this->playbackPlaying_)
                    return;
                if (this->effectivePlaybackVolume() <= 0.0)
                    this->stopPlaybackAudio();
                else if (this->audioPlayer_ == nullptr || !this->audioPlayer_->isActive())
                    this->startPlaybackAudio();
            });
    connect(this->playbackRangeButton_, &QPushButton::clicked, this, &MainWindow::onSelectPlaybackRange);
    connect(this->playbackCloseButton_, &QPushButton::clicked, this, &MainWindow::onPlaybackClose);
    connect(this->playbackExportButton_, &QPushButton::clicked, this, &MainWindow::onExportPlaybackCsv);
    connect(this->playbackZoomOutButton_, &QPushButton::clicked, this, [this]()
            { this->waveformWidget_->zoomTime(1.25); });
    connect(this->playbackZoomInButton_, &QPushButton::clicked, this, [this]()
            { this->waveformWidget_->zoomTime(0.8); });
    connect(this->playbackPanLeftButton_, &QPushButton::clicked, this, [this]()
            {
                this->pausePlayback();
                this->waveformWidget_->panTime(-0.2);
            });
    connect(this->playbackPanRightButton_, &QPushButton::clicked, this, [this]()
            {
                this->pausePlayback();
                this->waveformWidget_->panTime(0.2);
            });
    connect(this->waveformWidget_, &WaveformWidget::rangeSelected, this, &MainWindow::onWaveformRangeSelected);
    connect(this->waveformWidget_, &WaveformWidget::selectionStarted, this, [this]()
            { this->pausePlayback(); });
    connect(this->waveformWidget_, &WaveformWidget::resetViewRequested, this, &MainWindow::onResetView);
    connect(this->spectrumWidget_, &SpectrumWidget::selectionStarted, this, [this]()
            { this->pausePlayback(); });
    connect(this->spectrumWidget_, &SpectrumWidget::frequencyZoomChanged, this, [this]()
            { this->updateSpectrumZoomButtons(); });
    connect(this->spectrumZoomOutButton_, &QPushButton::clicked, this, [this]()
            {
                if (this->spectrumWidget_ != nullptr)
                    this->spectrumWidget_->zoomOutFrequency();
            });
    connect(this->spectrumResetZoomButton_, &QPushButton::clicked, this, [this]()
            {
                if (this->spectrumWidget_ != nullptr)
                    this->spectrumWidget_->resetFrequencyZoom();
            });
    connect(this->spectrumWidget_, &SpectrumWidget::frequencyRangeSelected,
            this, [this](double minHz, double maxHz)
            {
                this->statusBar()->showMessage(
                    I18N("频谱已放大: %1 - %2 Hz")
                        .arg(minHz, 0, 'f', 1)
                        .arg(maxHz, 0, 'f', 1),
                    4000);
                this->logMessage(LOG("Spectrum zoom: %1 - %2 Hz")
                                     .arg(minHz, 0, 'f', 1)
                                     .arg(maxHz, 0, 'f', 1));
            });
    connect(this->playbackSlider_, &QSlider::valueChanged, this, &MainWindow::onPlaybackSliderMoved);
    connect(this->autoFollowCheck_, &QAbstractButton::toggled, this, &MainWindow::onAutoFollowChanged);
    connect(this->freezeCheck_, &QAbstractButton::toggled, this, &MainWindow::onFreezeChanged);
    connect(this->windowSecondsSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &MainWindow::onWindowSecondsEdited);
    connect(this->windowApplyButton_, &QPushButton::clicked,
            this, &MainWindow::onApplyWindowSeconds);
    connect(this->yModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onYModeChanged);
    connect(this->yApplyButton_, &QPushButton::clicked, this, &MainWindow::onApplyYAxis);
    connect(this->spectrumToggleButton_, &QPushButton::toggled,
            this, &MainWindow::onSpectrumToggled);
    connect(this->spectrumWindowCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int)
            { this->applySpectrumSettings(); });
    connect(this->spectrumResampleButton_, &QPushButton::toggled, this, [this](bool enabled)
            {
                SetButtonAccent(this->spectrumResampleButton_, enabled);
                SetButtonAccent(this->spectrumResampleMenuButton_, enabled);
                SetButtonIcon(this->spectrumResampleMenuButton_, QStringLiteral("resample"),
                              enabled ? kIconOnAccent : kIconIdle);
                this->spectrumResampleButton_->setText(
                    enabled ? I18N("关闭重采样") : I18N("开启重采样"));
                this->spectrumResampleSpin_->setEnabled(enabled);
                this->spectrumResampleApplyButton_->setEnabled(enabled);
                if (!enabled)
                {
                    this->spectrumResampleRateHz_ = 0.0;
                    if (this->playbackSampleRateHz_ > 0.0)
                        this->spectrumResampleSpin_->setValue(this->playbackSampleRateHz_);
                }
                this->updateSpectrumResampleApplyState();
                this->applySpectrumSettings();
            });
    connect(this->spectrumResampleSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double)
            { this->updateSpectrumResampleApplyState(); });
    connect(this->spectrumResampleApplyButton_, &QPushButton::clicked, this, [this]()
            {
                if (this->spectrumResampleButton_->isChecked())
                {
                    const double fs = this->playbackSampleRateHz_ > 0.0
                                          ? this->playbackSampleRateHz_
                                          : this->currentSampleRateHz();
                    double rate = this->spectrumResampleSpin_->value();
                    if (fs > 0.0 && rate > fs)
                    {
                        rate = fs;
                        this->spectrumResampleSpin_->setValue(fs);
                    }
                    this->spectrumResampleRateHz_ = rate;
                }
                this->updateSpectrumResampleApplyState();
                this->applySpectrumSettings();
            });
    connect(this->stftWindowCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int)
            { this->applyStftSettings(); });
    connect(this->stftPowerCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int)
            {
                if (this->stftWidget_ != nullptr)
                {
                    this->stftWidget_->setStftPowerMode(
                        this->stftPowerCombo_->currentData().toInt() != 0);
                    this->stftWidget_->update();
                }
            });
    connect(this->stftApplyButton_, &QPushButton::clicked, this, [this]()
            { this->applyStftSettings(); });
    connect(this->waveformCursorsButton_, &QPushButton::toggled, this, [this](bool enabled)
            {
                SetButtonAccent(this->waveformCursorsButton_, enabled);
                SetButtonIcon(this->waveformCursorsButton_, QStringLiteral("cursors"),
                              enabled ? kIconOnAccent : kIconIdle);
                this->waveformWidget_->setMeasureCursorsVisible(enabled);
            });
    connect(this->stftCursorsButton_, &QPushButton::toggled, this, [this](bool enabled)
            {
                SetButtonAccent(this->stftCursorsButton_, enabled);
                SetButtonIcon(this->stftCursorsButton_, QStringLiteral("cursors"),
                              enabled ? kIconOnAccent : kIconIdle);
                this->stftWidget_->setStftMeasureCursorsVisible(enabled);
            });
    connect(this->spectrumFreqApplyButton_, &QPushButton::clicked, this, [this]()
            {
                const double min_hz = this->spectrumFreqMinSpin_->value();
                const double max_hz = this->spectrumFreqMaxSpin_->value();
                if (max_hz <= min_hz)
                {
                    this->statusBar()->showMessage(I18N("频率上限应大于下限"), 4000);
                    return;
                }
                this->spectrumWidget_->setFrequencyRange(min_hz, max_hz);
                this->updateSpectrum();
            });
    connect(this->stftFreqApplyButton_, &QPushButton::clicked, this, [this]()
            {
                const double min_hz = this->stftFreqMinSpin_->value();
                const double max_hz = this->stftFreqMaxSpin_->value();
                if (max_hz <= min_hz)
                {
                    this->statusBar()->showMessage(I18N("频率上限应大于下限"), 4000);
                    return;
                }
                this->stftWidget_->setFrequencyRange(min_hz, max_hz);
                this->updateSpectrum();
            });
    connect(spectrum_export_button, &QPushButton::clicked,
            this, &MainWindow::onExportSpectrumCsv);
    connect(stft_export_csv_button, &QPushButton::clicked,
            this, &MainWindow::onExportStftCsv);
    connect(stft_export_button, &QPushButton::clicked,
            this, &MainWindow::onExportStftPng);
    connect(this->spectrumTabs_, &QTabWidget::currentChanged, this, [this](int)
            { this->updateSpectrum(); });
    connect(this->yMinSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &MainWindow::onYRangeChanged);
    connect(this->yMaxSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &MainWindow::onYRangeChanged);
    connect(this->yZeroRangeSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &MainWindow::onYRangeChanged);
    connect(this->waveformWidget_, &WaveformWidget::yViewChanged,
            this, &MainWindow::onYViewChanged);
    connect(reset_view_button, &QPushButton::clicked, this, &MainWindow::onResetView);
    connect(this->waveformWidget_, &WaveformWidget::autoFollowChanged, this, [this](bool enabled)
            { this->autoFollowCheck_->setCheckedImmediately(enabled); });
    connect(this->hemisphereWidget_, &HemisphereWidget::beamDirectionPicked, this, &MainWindow::onBeamDirectionPicked);
    connect(this->altSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double)
            { this->hemisphereWidget_->setBeamDirection(this->altSpin_->value(), this->azSpin_->value()); });
    connect(this->azSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double)
            { this->hemisphereWidget_->setBeamDirection(this->altSpin_->value(), this->azSpin_->value()); });

    auto *file_menu = MakeMenu(this);
    QAction *open_playback_action = file_menu->addAction(I18N("打开..."));
    open_playback_action->setIcon(makeSvgIcon(QStringLiteral(":/icons/action/open.svg"), kIconIdle, 16));
    open_playback_action->setShortcut(QKeySequence::Open);
    this->addAction(open_playback_action);
    connect(open_playback_action, &QAction::triggered, this, &MainWindow::onOpenMediaFile);

    this->recentRecordingsMenu_ = new RoundedMenu(file_menu);
    this->recentRecordingsMenu_->setTitle(I18N("最近录制"));
    file_menu->addMenu(this->recentRecordingsMenu_);
    this->rebuildRecentRecordingsMenu();

    QAction *open_recording_action = file_menu->addAction(I18N("打开录制目录"));
    connect(open_recording_action, &QAction::triggered, this, &MainWindow::openRecordingDirectory);
    QAction *open_log_action = file_menu->addAction(I18N("打开日志目录"));
    open_log_action->setShortcut(QKeySequence(QStringLiteral("Ctrl+L")));
    this->addAction(open_log_action);
    connect(open_log_action, &QAction::triggered, this, &MainWindow::openLogDirectory);

    file_menu->addSeparator();
    QAction *quit_action = file_menu->addAction(I18N("退出"));
    quit_action->setShortcut(QKeySequence::Quit);
    this->addAction(quit_action);
    connect(quit_action, &QAction::triggered, this, [this]()
            { this->close(); });
    connect(file_button, &QPushButton::clicked, this, [this, file_button, file_menu]()
            { file_menu->exec(file_button->mapToGlobal(QPoint(0, file_button->height()))); });

    auto *tools_menu = MakeMenu(this);
    QAction *connect_board_action = tools_menu->addAction(I18N("连接板卡"));
    connect_board_action->setIcon(makeSvgIcon(QStringLiteral(":/icons/action/link.svg"), kIconIdle, 16));
    connect(connect_board_action, &QAction::triggered, this, &MainWindow::onBoardConnectClicked);
    QAction *connect_mock_action = tools_menu->addAction(I18N("连接本地 Mock"));
    connect(connect_mock_action, &QAction::triggered, this, &MainWindow::onMockClicked);
    QAction *disconnect_action = tools_menu->addAction(I18N("断开连接"));
    connect(disconnect_action, &QAction::triggered, this, &MainWindow::onDisconnectClicked);
    tools_menu->addSeparator();
    this->recordAction_ = tools_menu->addAction(I18N("开始/停止录制"));
    this->recordAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+R")));
    this->addAction(this->recordAction_);
    connect(this->recordAction_, &QAction::triggered, this, &MainWindow::onRecordClicked);
    this->scanRecordAction_ = tools_menu->addAction(I18N("开始/停止扫描录制"));
    this->scanRecordAction_->setShortcut(
        QKeySequence(QStringLiteral("Ctrl+Shift+R")));
    this->addAction(this->scanRecordAction_);
    connect(this->scanRecordAction_, &QAction::triggered, this, &MainWindow::onScanRecordClicked);
    QAction *start_action = tools_menu->addAction(I18N("启动波束形成"));
    start_action->setShortcut(QKeySequence(Qt::Key_F5));
    this->addAction(start_action);
    connect(start_action, &QAction::triggered, this, &MainWindow::onStart);
    QAction *stop_action = tools_menu->addAction(I18N("停止波束形成"));
    stop_action->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F5));
    this->addAction(stop_action);
    connect(stop_action, &QAction::triggered, this, &MainWindow::onStop);
    QAction *reset_action = tools_menu->addAction(I18N("重启波束形成"));
    reset_action->setShortcut(QKeySequence(Qt::Key_F6));
    this->addAction(reset_action);
    connect(reset_action, &QAction::triggered, this, &MainWindow::onReset);
    tools_menu->addSeparator();
    this->spectrumAction_ = tools_menu->addAction(I18N("显示频谱"));
    this->spectrumAction_->setCheckable(true);
    this->spectrumAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+P")));
    this->addAction(this->spectrumAction_);
    connect(this->spectrumAction_, &QAction::toggled, this, [this](bool checked)
            {
                if (this->spectrumToggleButton_ != nullptr &&
                    this->spectrumToggleButton_->isChecked() != checked)
                    this->spectrumToggleButton_->setChecked(checked);
            });
    this->expandPlotAction_ = tools_menu->addAction(I18N("展开/收起图表"));
    this->expandPlotAction_->setCheckable(true);
    this->expandPlotAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));
    this->addAction(this->expandPlotAction_);
    connect(this->expandPlotAction_, &QAction::toggled,
            this, &MainWindow::setSpectrumPlotExpanded);
    this->checkUpdatesAction_ = tools_menu->addAction(I18N("检查更新..."));
    this->checkUpdatesAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+U")));
    this->addAction(this->checkUpdatesAction_);
    connect(this->checkUpdatesAction_, &QAction::triggered, this, &MainWindow::onCheckForUpdates);
    QAction *tools_log_action = tools_menu->addAction(I18N("打开日志目录"));
    connect(tools_log_action, &QAction::triggered, this, &MainWindow::openLogDirectory);
    connect(tools_button, &QPushButton::clicked, this, [this, tools_button, tools_menu]()
            { tools_menu->exec(tools_button->mapToGlobal(QPoint(0, tools_button->height()))); });

    auto *help_menu = MakeMenu(this);
    QAction *help_cn_action = help_menu->addAction(I18N("使用说明（中文）"));
    connect(help_cn_action, &QAction::triggered, this, []()
            {
                QDesktopServices::openUrl(QUrl(
                    QStringLiteral("https://github.com/ShixuanLiu9527/beamedge-client/blob/main/docs/usage_cn.md")));
            });
    QAction *help_en_action = help_menu->addAction(I18N("User Guide (English)"));
    connect(help_en_action, &QAction::triggered, this, []()
            {
                QDesktopServices::openUrl(QUrl(
                    QStringLiteral("https://github.com/ShixuanLiu9527/beamedge-client/blob/main/docs/usage.md")));
            });
    QAction *github_action = help_menu->addAction(I18N("开发者 GitHub"));
    github_action->setIcon(makeSvgIcon(QStringLiteral(":/icons/action/web.svg"), kIconIdle, 16));
    connect(github_action, &QAction::triggered, this, []()
            {
                QDesktopServices::openUrl(
                    QUrl(QStringLiteral("https://github.com/ShixuanLiu9527")));
            });
    QAction *version_action = help_menu->addAction(I18N("版本信息"));
    connect(version_action, &QAction::triggered, this, &MainWindow::onShowAbout);
    QAction *licenses_action = help_menu->addAction(I18N("第三方许可证"));
    connect(licenses_action, &QAction::triggered, this, &MainWindow::onShowAbout);
    QAction *release_action = help_menu->addAction(I18N("发布说明"));
    release_action->setIcon(makeSvgIcon(QStringLiteral(":/icons/action/web.svg"), kIconIdle, 16));
    connect(release_action, &QAction::triggered, this, []()
            {
                QDesktopServices::openUrl(QUrl(
                    QStringLiteral("https://github.com/ShixuanLiu9527/beamedge-client/releases/tag/v%1")
                        .arg(QCoreApplication::applicationVersion())));
            });
    connect(help_button, &QPushButton::clicked, this, [this, help_button, help_menu]()
            { help_menu->exec(help_button->mapToGlobal(QPoint(0, help_button->height()))); });

    auto *settings_action = new QAction(this);
    settings_action->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    this->addAction(settings_action);
    connect(settings_action, &QAction::triggered, this, &MainWindow::onOpenSettings);
    connect(settings_button, &QPushButton::clicked, this, &MainWindow::onOpenSettings);

}

void beamedge::client::MainWindow::setupNetwork()
{
    this->networkThread_ = new QThread(this);
    this->client_ = new ControlClient(this->beamQueue_, this->scanQueue_, this->inferenceQueue_,
                                      this->config_.commandTimeoutMs,
                                      this->config_.heartbeatIntervalMs,
                                      this->config_.heartbeatTimeoutMs);
    this->client_->setRecorder(this->recorder_);
    this->client_->setScanRecorder(this->scanRecorder_);
    this->client_->moveToThread(this->networkThread_);

    connect(this->networkThread_, &QThread::started, this->client_, &ControlClient::initialize);
    connect(this->networkThread_, &QThread::finished, this->client_, &QObject::deleteLater);
    connect(this->client_, &ControlClient::connectionChanged, this, &MainWindow::onConnectionChanged);
    connect(this->client_, &ControlClient::commandFinished, this, &MainWindow::onCommandFinished);
    connect(this->client_, &ControlClient::protocolError, this, &MainWindow::onProtocolError);
    this->networkThread_->start();
    this->createDeviceManagementPanel();
}

void beamedge::client::MainWindow::createDeviceManagementPanel()
{
    if (this->deviceManagementPanel_ != nullptr || this->deviceManagementHost_ == nullptr ||
        this->client_ == nullptr)
        return;
    const QString host = this->currentHost_.isEmpty() ? this->config_.host : this->currentHost_;
    const quint16 port = this->currentPort_ != 0 ? this->currentPort_ : this->config_.port;
    auto *panel = new ServerManagementDialog(this->client_,
                                             host,
                                             port,
                                             this->config_.updatePort,
                                             this->config_.updateToken,
                                             this->serverLimits_,
                                             this->serverVersion_,
                                             this->deviceManagementHost_);
    this->deviceManagementPanel_ = panel;
    if (auto *host_layout = qobject_cast<QVBoxLayout *>(
            this->deviceManagementHost_->layout()))
        host_layout->addWidget(panel);
    connect(panel, &ServerManagementDialog::logMessage,
            this, [this](const QString &message)
            { this->logMessage(message); });
    connect(panel, &ServerManagementDialog::updateTokenChanged,
            this, [this](const QString &token)
            {
                AppConfig updated = this->config_;
                updated.updateToken = token;
                QString error;
                if (!saveAppConfig(updated, &error))
                {
                    this->logMessage(LOG("Failed to save update token: ") + error);
                    return;
                }
                this->config_ = updated;
                this->logMessage(LOG("Update token updated"));
            });
    connect(panel, &ServerManagementDialog::serverUpdateActiveChanged,
            this, [this](bool active)
            {
                this->boardMonitorPaused_ = active;
                if (active)
                {
                    if (this->boardMonitorTimer_ != nullptr)
                        this->boardMonitorTimer_->stop();
                    if (this->standbyClient_ != nullptr && this->standbyClient_->isActive())
                        this->standbyClient_->cancel();
                }
                else
                {
                    this->syncDeviceManagementTarget();
                    this->updateBoardMonitorTimer();
                    if (this->boardMonitorActive_)
                        this->pollBoardStatus();
                }
            });
    this->syncDeviceManagementTarget();
}

void beamedge::client::MainWindow::syncDeviceManagementTarget()
{
    if (this->deviceManagementPanel_ == nullptr)
        return;
    const QString host = this->currentHost_.isEmpty() ? this->config_.host : this->currentHost_;
    const quint16 port = this->currentPort_ != 0 ? this->currentPort_ : this->config_.port;
    this->deviceManagementPanel_->setConnectionTarget(host, port, this->config_.updatePort);
}

void beamedge::client::MainWindow::shutdownNetwork()
{
    QThread *thread = this->networkThread_;
    ControlClient *client = this->client_;
    this->networkThread_ = nullptr;
    this->client_ = nullptr;
    if (thread == nullptr)
        return;
    thread->setParent(nullptr);
    if (client != nullptr && thread->isRunning())
    {
        QMetaObject::invokeMethod(client,
                                  [client]()
                                  {
                                      client->doShutdown();
                                      if (QThread *current = QThread::currentThread())
                                          current->quit();
                                  },
                                  Qt::QueuedConnection);
    }
    if (thread->isRunning())
    {
        if (!thread->wait(5000))
        {
            qWarning() << "[client] network thread did not stop in time; terminating";
            thread->terminate();
            thread->wait(1000);
        }
    }
    if (thread->isRunning())
        return;
    delete thread;
}

void beamedge::client::MainWindow::closeEvent(QCloseEvent *event)
{
    this->closing_ = true;
    if (this->dataTimer_ != nullptr)
        this->dataTimer_->stop();
    if (this->statusTimer_ != nullptr)
        this->statusTimer_->stop();
    if (this->recordPulseTimer_ != nullptr)
        this->recordPulseTimer_->stop();
    if (this->connectSpinnerTimer_ != nullptr)
        this->connectSpinnerTimer_->stop();
    if (this->reconnectTimer_ != nullptr)
        this->reconnectTimer_->stop();
    if (this->boardMonitorTimer_ != nullptr)
        this->boardMonitorTimer_->stop();
    if (this->standbyClient_ != nullptr)
        this->standbyClient_->cancel();
    if (this->playbackTimer_ != nullptr)
        this->playbackTimer_->stop();
    if (this->scanPlaybackTimer_ != nullptr)
        this->scanPlaybackTimer_->stop();
    if (this->recordingUi_ || this->recordingFinalizing_ ||
        (this->recorder_ && this->recorder_->isActive()))
    {
        this->stopRecording(QStringLiteral("application closing"), false);
        if (this->recorder_)
            this->recorder_->wait();
        this->maybeFinishRecording();
    }
    if (this->scanRecordingUi_ || this->scanRecordingFinalizing_ ||
        (this->scanRecorder_ && this->scanRecorder_->isActive()))
    {
        this->stopScanRecording(QStringLiteral("application closing"), false);
        if (this->scanRecorder_)
            this->scanRecorder_->wait();
        this->maybeFinishScanRecording();
    }

    this->config_.recordingDirectory = this->recordingDirectoryPath();
    QString config_error;
    if (!saveAppConfig(this->config_, &config_error))
        this->logMessage(LOG("Failed to save configuration: ") + config_error);

    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), this->saveGeometry());
    this->shutdownNetwork();
    QMainWindow::closeEvent(event);
}

// Software logs must be English-only: no Chinese characters are allowed in the
// UI log panel or the rotating client log file. Keep log message literals in
// English and translate any localized text before passing it here.
void beamedge::client::MainWindow::logMessage(const QString &message)
{
    if (this->logView_ == nullptr)
        return;
    const QString line = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")) +
                         QStringLiteral("  ") + message;
    qInfo().noquote() << line;
    this->logView_->appendPlainText(line);
}

void beamedge::client::MainWindow::sendCommand(const QString &cmd, const QJsonObject &params)
{
    if (this->client_ == nullptr)
        return;
    const QByteArray compact = QJsonDocument(params).toJson(QJsonDocument::Compact);
    this->logMessage(QStringLiteral("-> %1 %2").arg(cmd, QString::fromUtf8(compact)));
    this->client_->sendCommand(cmd, params);
}

void beamedge::client::MainWindow::connectToServer(const QString &host, quint16 port)
{
    this->updaterGateRequired_ = true;
    this->requestConnection(host, port, I18N("连接"));
}

void beamedge::client::MainWindow::openPlayback(const QString &path)
{
    this->loadPlaybackFile(path);
}

void beamedge::client::MainWindow::openScanPlayback(const QString &path)
{
    this->loadScanPlaybackFile(path);
}

void beamedge::client::MainWindow::setTabIndex(int index)
{
    if (index >= 0 && index < this->tabs_->count())
        this->tabs_->setCurrentIndex(index);
}

void beamedge::client::MainWindow::onConnectionButtonClicked()
{
    if (this->boardOnline() ||
        (this->connectionRequested_ && this->updaterGatePending_ &&
         !this->connected_ && !this->connecting_))
    {
        this->onDisconnectClicked();
        return;
    }
    this->onBoardConnectClicked();
}

void beamedge::client::MainWindow::onDisconnectClicked()
{
    if (!this->connected_ && !this->connecting_ && !this->updaterOnline_ &&
        !this->boardMonitorActive_ && !this->connectionRequested_)
        return;
    this->reconnectSuppressed_ = true;
    this->reconnectAttempting_ = false;
    this->reconnectAttempt_ = 0;
    this->connectionRequested_ = false;
    this->updaterGatePending_ = false;
    if (this->reconnectTimer_ != nullptr)
        this->reconnectTimer_->stop();
    this->restartServerPending_ = false;
    this->stopBoardMonitor();
    this->logMessage(LOG("Disconnect from board"));
    if (this->client_ != nullptr && (this->connected_ || this->connecting_))
    {
        this->client_->disconnectFromServer();
    }
    else
    {
        this->connecting_ = false;
        this->connected_ = false;
        this->identityConfirmed_ = false;
        this->updateConnectionStatus(I18N("未连接"));
        this->setConnectedUi(false);
        this->updateConnectSpinnerState();
        this->updateConnectionButtons();
    }
}

void beamedge::client::MainWindow::onRestartServer()
{
    if (!this->serverReady() || this->restartServerPending_)
        return;
    if (this->recordingUi_ || this->scanRecordingUi_)
    {
        this->logMessage(LOG("Cannot stop or restart the beamformer while recording"));
        this->statusBar()->showMessage(
            I18N("录制中不可停止或重启波束形成器, 请先停止录制."), 4000);
        return;
    }
    this->restartServerPending_ = true;
    this->logMessage(LOG("Requesting server restart"));
    this->statusBar()->showMessage(I18N("正在重启服务器..."), 4000);
    this->updateConnectionButtons();
    this->sendCommand(QStringLiteral("restart_server"));
}

void beamedge::client::MainWindow::requestConnection(const QString &host,
                                                     quint16 port,
                                                     const QString &source)
{
    if (this->connected_)
    {
        this->logMessage(LOG("Already connected; ignoring duplicate connection request"));
        return;
    }
    if (this->connecting_)
    {
        this->logMessage(LOG("Connecting; ignoring duplicate connection request"));
        return;
    }
    const QString clean_host = host.trimmed();
    if (!isValidHost(clean_host) || port == 0)
    {
        this->logMessage(LOG("Invalid address or port"));
        QMessageBox::warning(this, I18N("连接"),
                             I18N("地址或端口无效,请在设置中检查板卡连接配置"));
        return;
    }
    this->currentHost_ = clean_host;
    this->currentPort_ = port;
    this->syncDeviceManagementTarget();
    this->connectSource_ = source;
    this->updaterGateRequired_ = true;
    this->connectionRequested_ = true;
    this->updaterGatePending_ = true;
    this->updaterOnline_ = false;
    this->standbyState_.clear();
    this->standbyStatusErrorLogged_ = false;
    this->reconnectSuppressed_ = false;
    this->reconnectAttempting_ = false;
    this->reconnectAttempt_ = 0;
    this->restartServerPending_ = false;
    this->identityConfirmed_ = false;
    if (this->reconnectTimer_ != nullptr)
        this->reconnectTimer_->stop();
    if (this->standbyClient_ != nullptr && this->standbyClient_->isActive())
        this->standbyClient_->cancel();
    this->startBoardMonitor();
    this->pollBoardStatus();
    this->updateConnectionStatus(I18N("正在连接升级服务..."));
    this->statusBar()->showMessage(I18N("正在连接升级服务..."), 4000);
    this->updateConnectionButtons();
    this->updateConnectSpinnerState();
    this->logMessage(QStringLiteral("%1 %2:%3: checking updater service before control connection")
                         .arg(I18n::englishText(source), clean_host)
                         .arg(port));
}

bool beamedge::client::MainWindow::startConnection(const QString &host, quint16 port, const QString &source,
                                                bool reconnect)
{
    if (this->connected_)
    {
        this->logMessage(LOG("Already connected; ignoring duplicate connection request"));
        return false;
    }
    if (this->connecting_)
    {
        this->logMessage(LOG("Connecting; ignoring duplicate connection request"));
        return false;
    }
    if (this->updaterGateRequired_ &&
        (!this->updaterOnline_ || this->standbyHoldsControl()))
    {
        this->connectionRequested_ = true;
        this->updaterGatePending_ = !this->standbyHoldsControl();
        this->logMessage(LOG("Updater service unavailable or board in standby; delaying control connection"));
        this->startBoardMonitor();
        this->updateBoardMonitorTimer();
        this->updateConnectionButtons();
        this->refreshConnectionStatusDisplay();
        return false;
    }
    if (this->standbyHoldsControl())
    {
        this->logMessage(LOG("Board is in standby mode; skipping control port connection"));
        this->updateBoardMonitorTimer();
        this->refreshConnectionStatusDisplay();
        return false;
    }
    if (!reconnect)
    {
        this->reconnectSuppressed_ = false;
        this->reconnectAttempting_ = false;
        this->reconnectAttempt_ = 0;
        if (this->reconnectTimer_ != nullptr)
            this->reconnectTimer_->stop();
    }
    const QString clean_host = host.trimmed();
    if (!isValidHost(clean_host) || port == 0)
    {
        this->logMessage(LOG("Invalid address or port"));
        this->reconnectAttempting_ = false;
        if (!reconnect)
        {
            QMessageBox::warning(this, I18N("连接"),
                                 I18N("地址或端口无效,请在设置中检查板卡连接配置"));
        }
        return false;
    }

    this->currentHost_ = clean_host;
    this->currentPort_ = port;
    this->syncDeviceManagementTarget();
    this->connectSource_ = source;
    this->connectionRequested_ = true;
    this->updaterGatePending_ = false;
    this->reconnectAttempting_ = reconnect;
    this->identityConfirmed_ = false;
    this->connecting_ = true;
    if (this->updaterGateRequired_)
    {
        this->startBoardMonitor();
    }
    else if (this->boardMonitorActive_)
    {
        this->stopBoardMonitor();
    }
    this->setConnectingUi(true);
    this->updateConnectionButtons();
    this->updateConnectSpinnerState();
    this->logMessage(QStringLiteral("%1 %2:%3 ...").arg(I18n::englishText(source), clean_host).arg(port));
    this->client_->connectToServer(clean_host, port, this->config_.connectTimeoutMs);
    return true;
}

void beamedge::client::MainWindow::scheduleReconnect(const QString &reason)
{
    if (this->closing_ || this->reconnectSuppressed_ || !this->config_.autoReconnect)
        return;
    if (this->connected_ || this->connecting_)
        return;
    if (this->currentHost_.isEmpty() || this->currentPort_ == 0)
        return;
    if (this->standbyHoldsControl() ||
        (this->updaterGateRequired_ && !this->updaterOnline_))
    {
        if (this->reconnectTimer_ != nullptr)
            this->reconnectTimer_->stop();
        this->reconnectAttempt_ = 0;
        if (this->updaterGateRequired_ && !this->updaterOnline_)
        {
            this->updaterGatePending_ = this->connectionRequested_;
            this->updateBoardMonitorTimer();
            this->pollBoardStatus();
        }
        this->updateConnectionButtons();
        this->refreshConnectionStatusDisplay();
        this->updateConnectSpinnerState();
        return;
    }
    if (this->reconnectTimer_ == nullptr || this->reconnectTimer_->isActive())
        return;

    ++this->reconnectAttempt_;
    const int exponent = std::min(this->reconnectAttempt_ - 1, 4);
    const int delay_ms = std::min(15000, 1000 << exponent);
    this->logMessage(LOG("Connection unavailable (%1); auto-reconnect attempt %3 in %2 s")
                         .arg(I18n::englishText(reason))
                         .arg(delay_ms / 1000)
                         .arg(this->reconnectAttempt_));
    this->reconnectTimer_->start(delay_ms);
    this->updateConnectionStatus(I18N("重连等待 %1 s").arg(delay_ms / 1000));
    this->statusBar()->showMessage(
        I18N("连接已断开, %1 秒后自动重连").arg(delay_ms / 1000), delay_ms);
    this->updateConnectSpinnerState();
}

void beamedge::client::MainWindow::attemptReconnect()
{
    if (this->closing_ || this->reconnectSuppressed_ || !this->config_.autoReconnect)
        return;
    if (this->connected_ || this->connecting_)
        return;
    if (this->currentHost_.isEmpty() || this->currentPort_ == 0)
        return;
    if (this->standbyHoldsControl() ||
        (this->updaterGateRequired_ && !this->updaterOnline_))
    {
        this->scheduleReconnect(I18N("等待升级服务"));
        return;
    }
    this->updateConnectionStatus(I18N("重连中..."));
    if (!this->startConnection(this->currentHost_, this->currentPort_,
                               I18N("自动重连"), true))
    {
        this->scheduleReconnect(I18N("重连失败"));
    }
}

void beamedge::client::MainWindow::updateDataWatchdog(qint64 now)
{
    if (!this->connected_)
    {
        this->dataStalled_ = false;
        return;
    }
    if (!this->deviceRunning_ || !this->identityConfirmed_)
    {
        if (this->dataStalled_)
        {
            this->dataStalled_ = false;
            this->updateConnectionStatus(I18N("已连接"));
        }
        return;
    }
    if (this->client_ != nullptr)
        this->lastBeamFrameMs_ = std::max(this->lastBeamFrameMs_, this->client_->lastBfFrameMs());
    if (this->lastBeamFrameMs_ <= 0)
    {
        this->lastBeamFrameMs_ = now;
        return;
    }

    const qint64 silence_ms = now - this->lastBeamFrameMs_;
    if (silence_ms < this->config_.dataTimeoutMs)
    {
        if (this->dataStalled_)
        {
            this->dataStalled_ = false;
            this->updateConnectionStatus(I18N("已连接"));
            this->statusBar()->showMessage(I18N("数据流已恢复"), 4000);
            this->logMessage(LOG("Data stream recovered"));
        }
        return;
    }

    if (!this->dataStalled_)
    {
        this->dataStalled_ = true;
        this->logMessage(LOG("Data watchdog: no BF frames received for %1 s")
                             .arg(silence_ms / 1000.0, 0, 'f', 1));
        this->updateConnectionStatus(I18N("数据流中断"));
        this->statusBar()->showMessage(I18N("数据流中断, 正在检查连接"), 5000);
    }

    if (silence_ms >= static_cast<qint64>(this->config_.dataTimeoutMs) * 3)
    {
        this->logMessage(LOG("Data stream still interrupted; reconnecting to the server"));
        this->dataStalled_ = false;
        this->lastBeamFrameMs_ = 0;
        if (this->client_ != nullptr)
            this->client_->disconnectFromServer();
    }
}

void beamedge::client::MainWindow::updateDiskStatus(qint64 now)
{
    if (this->diskStatusLabel_ == nullptr || now - this->lastDiskMonitorMs_ < 5000)
        return;
    this->lastDiskMonitorMs_ = now;

    const QString directory = this->recordingDirectoryPath();
    QStorageInfo storage(directory);
    if (!storage.isValid() || !storage.isReady())
    {
        this->diskStatusLabel_->setText(I18N("磁盘: 无法读取录制目录"));
        this->diskStatusLabel_->setToolTip(directory);
        this->diskStatusLabel_->setStyleSheet(QString());
        return;
    }

    const qint64 available = storage.bytesAvailable();
    const qint64 total = storage.bytesTotal();
    const double available_gb = available / (1024.0 * 1024.0 * 1024.0);
    const double total_gb = total / (1024.0 * 1024.0 * 1024.0);
    QString text = I18N("磁盘: %1/%2 GB 可用")
                       .arg(available_gb, 0, 'f', 1)
                       .arg(total_gb, 0, 'f', 1);

    const double fs = this->currentSampleRateHz();
    const int bits = this->config_.recordingBitDepth == 32 ? 32 : 16;
    const double bytes_per_second = fs * bits / 8.0;
    if (fs > 0.0 && bytes_per_second > 0.0)
    {
        const double hours = available / bytes_per_second / 3600.0;
        text += I18N(", BF 约 %1 h").arg(hours, 0, 'f', 1);
    }
    if (available < 100LL * 1024 * 1024)
        text += I18N(" (空间不足)");
    else if (available < 1024LL * 1024 * 1024)
        text += I18N(" (空间偏低)");

    this->diskStatusLabel_->setText(text);
    this->diskStatusLabel_->setStyleSheet(
        available < 1024LL * 1024 * 1024 ? QStringLiteral("color: #d9534f;")
                                         : QString());
    this->diskStatusLabel_->setToolTip(
        I18N("录制目录: %1\n可用: %2 GB\n总计: %3 GB")
            .arg(QDir::toNativeSeparators(directory))
            .arg(available_gb, 0, 'f', 2)
            .arg(total_gb, 0, 'f', 2));

    const int level = available < 100LL * 1024 * 1024
                          ? 2
                          : (available < 1024LL * 1024 * 1024 ? 1 : 0);
    if (level > this->diskWarningLevel_)
    {
        this->logMessage(LOG("Low disk space: recording folder has %1 GB free")
                             .arg(available_gb, 0, 'f', 2));
        this->statusBar()->showMessage(
            I18N("磁盘空间不足: 录制目录剩余 %1 GB").arg(available_gb, 0, 'f', 2), 8000);
    }
    else if (level < this->diskWarningLevel_)
    {
        this->logMessage(LOG("Disk space recovered: recording folder has %1 GB free")
                             .arg(available_gb, 0, 'f', 2));
    }
    this->diskWarningLevel_ = level;
}

void beamedge::client::MainWindow::addRecentRecording(const QString &path)
{
    if (path.trimmed().isEmpty())
        return;
    const QString clean = QFileInfo(path).absoluteFilePath();
    this->recentRecordings_.removeAll(clean);
    this->recentRecordings_.prepend(clean);
    while (this->recentRecordings_.size() > 10)
        this->recentRecordings_.removeLast();
    QSettings().setValue(QStringLiteral("recent/recordings"), this->recentRecordings_);
    this->rebuildRecentRecordingsMenu();
}

void beamedge::client::MainWindow::rebuildRecentRecordingsMenu()
{
    if (this->recentRecordingsMenu_ == nullptr)
        return;
    this->recentRecordingsMenu_->clear();
    bool added = false;
    for (const QString &path : this->recentRecordings_)
    {
        const QFileInfo info(path);
        if (!info.exists() || !info.isFile())
            continue;
        QAction *action = this->recentRecordingsMenu_->addAction(info.fileName());
        action->setToolTip(QDir::toNativeSeparators(path));
        connect(action, &QAction::triggered, this, [this, path]()
                {
                    if (path.endsWith(QStringLiteral(".escn"), Qt::CaseInsensitive))
                        this->openScanPlayback(path);
                    else
                        this->openPlayback(path);
                });
        added = true;
    }
    if (!added)
    {
        QAction *empty = this->recentRecordingsMenu_->addAction(I18N("（暂无）"));
        empty->setEnabled(false);
    }
    this->recentRecordingsMenu_->addSeparator();
    QAction *clear = this->recentRecordingsMenu_->addAction(I18N("清除最近记录"));
    connect(clear, &QAction::triggered, this, [this]()
            {
                this->recentRecordings_.clear();
                QSettings().setValue(QStringLiteral("recent/recordings"), this->recentRecordings_);
                this->rebuildRecentRecordingsMenu();
            });
}

void beamedge::client::MainWindow::openRecordingDirectory()
{
    const QString directory = this->recordingDirectoryPath();
    if (!QDir().mkpath(directory))
    {
        QMessageBox::warning(this, I18N("打开录制目录"),
                             I18N("无法创建录制目录: %1").arg(directory));
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(directory));
}

void beamedge::client::MainWindow::openLogDirectory()
{
    const QString directory = QFileInfo(beamedge::client::logFilePath()).absolutePath();
    if (!QDir().mkpath(directory))
    {
        QMessageBox::warning(this, I18N("打开日志目录"),
                             I18N("无法创建日志目录: %1").arg(directory));
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(directory));
}

void beamedge::client::MainWindow::checkForUpdates(bool manual)
{
    if (this->updateChecker_ == nullptr)
        return;
    if (this->updateChecker_->isChecking())
    {
        if (manual)
            this->statusBar()->showMessage(I18N("正在检查更新..."), 3000);
        return;
    }
    this->updateCheckManual_ = manual;
    if (this->checkUpdatesAction_ != nullptr)
        this->checkUpdatesAction_->setEnabled(false);
    if (manual)
        this->statusBar()->showMessage(I18N("正在检查更新..."), 3000);
    this->updateChecker_->checkLatest();
}

void beamedge::client::MainWindow::onCheckForUpdates()
{
    this->checkForUpdates(true);
}

void beamedge::client::MainWindow::onShowAbout()
{
    AboutDialog dialog(this);
    dialog.exec();
}

bool beamedge::client::MainWindow::hasRecordingDiskSpace(qint64 required_bytes, bool notify)
{
    const QString directory = this->recordingDirectoryPath();
    QDir().mkpath(directory);
    QStorageInfo storage(directory);
    if (!storage.isValid() || !storage.isReady())
    {
        this->logMessage(LOG("Unable to read free space for recording directory: ") + directory);
        return true;
    }
    const qint64 available = storage.bytesAvailable();
    this->lastDiskCheckMs_ = QDateTime::currentMSecsSinceEpoch();
    if (available >= required_bytes)
        return true;

    const QString message =
        I18N("录制目录剩余空间不足: %1 MB, 至少需要 %2 MB. 请清理磁盘后重试.")
            .arg(available / (1024.0 * 1024.0), 0, 'f', 0)
            .arg(required_bytes / (1024.0 * 1024.0), 0, 'f', 0);
    this->logMessage(LOG("Low disk space: recording directory has %1 MB free, at least %2 MB required")
                         .arg(available / (1024.0 * 1024.0), 0, 'f', 0)
                         .arg(required_bytes / (1024.0 * 1024.0), 0, 'f', 0));
    if (notify)
        QMessageBox::warning(this, I18N("磁盘空间不足"), message);
    return false;
}

void beamedge::client::MainWindow::onMockClicked()
{
    this->updaterGateRequired_ = false;
    this->startConnection(QStringLiteral("127.0.0.1"), 18080, I18N("本地 Mock"));
}

void beamedge::client::MainWindow::onBoardConnectClicked()
{
    this->updaterGateRequired_ = true;
    this->requestConnection(this->config_.host, this->config_.port, I18N("连接板卡"));
}

void beamedge::client::MainWindow::onConnectionChanged(bool connected, const QString &detail)
{
    if (this->closing_)
        return;
    this->restartServerPending_ = false;
    this->runCommandPending_ = false;
    if (detail == QStringLiteral("连接中..."))
    {
        this->connecting_ = true;
        this->setConnectingUi(true);
        this->updateConnectionStatus(I18N("连接中..."));
        this->statusBar()->showMessage(I18N("连接中..."), 4000);
        this->updateConnectSpinnerState();
        this->logMessage(LOG("Connection status: ") + I18n::englishText(detail));
        return;
    }
    this->connecting_ = false;
    this->connected_ = connected;
    if (connected)
    {
        const bool was_reconnect = this->reconnectAttempting_;
        this->reconnectAttempting_ = false;
        this->reconnectAttempt_ = 0;
        if (this->reconnectTimer_ != nullptr)
            this->reconnectTimer_->stop();
        this->lastBeamFrameMs_ = QDateTime::currentMSecsSinceEpoch();
        this->dataStalled_ = false;
        if (was_reconnect)
            this->logMessage(LOG("Auto-reconnect succeeded"));
    }
    else
    {
        this->lastBeamFrameMs_ = 0;
    }
    this->identityConfirmed_ = false;
    this->scanTogglePending_ = false;
    this->applyParametersPending_ = false;
    this->applyBeamformerPending_ = false;
    this->applyRedirectPending_ = false;
    this->algorithmSyncAttempted_ = false;
    this->appliedAlgorithmValid_ = false;
    this->powerModePreferenceSynced_ = false;
    this->appliedBeamformerValid_ = false;
    this->appliedRedirectValid_ = false;
    if (!connected)
    {
        this->connectSource_.clear();
        if (this->settingsApplyActive_)
            this->noteSettingsApplyFailure(I18N("连接已断开"));
    }
    this->setConnectedUi(connected);
    if (connected)
    {
        this->updateConnectionStatus(I18N("已连接"));
        this->serverInfoLabel_->clear();
        this->statusBar()->showMessage(I18N("已连接, 确认服务器身份..."), 5000);
    }
    else
    {
        this->updateConnectionStatus(I18N("未连接"));
        this->serverInfoLabel_->clear();
        this->statusBar()->showMessage(I18n::text(detail), 5000);
    }
    this->updateConnectSpinnerState();
    this->updateApplyFeedback();
    this->logMessage(LOG("Connection status: ") + I18n::englishText(detail));
    if (connected)
    {
        this->clearData();
        this->sendCommand(QStringLiteral("ack"));
    }
    else
    {
        this->beamformerName_.clear();
        this->hardwareSamplingFrequency_ = 0.0;
        this->hardwareConfiguredFrequency_ = 0.0;
        this->updateHardwareFsUi();
        this->deviceRunning_ = false;
        this->inferenceReady_ = false;
        this->scanEnabled_ = false;
        this->updateScanControlsUi();
        this->faultValid_ = false;
        this->faultIdentity_ = -1;
        this->latestInference_ = InferenceFrame();
        this->hasInference_ = false;
        this->lastInferenceSequence_ = -1;
        this->inferenceTensorLength_ = 0;
        if (this->inferenceQueue_ != nullptr)
            this->inferenceQueue_->clear();
        if (this->inferenceBarWidget_ != nullptr)
        {
            this->inferenceBarWidget_->clear();
            this->inferenceBarWidget_->setExpectedLength(0);
        }
        if (this->recordingUi_)
            this->stopRecording(QStringLiteral("connection lost"), false);
        if (this->scanRecordingUi_)
            this->stopScanRecording(QStringLiteral("connection lost"), false);
        if (this->settingsDialog_ != nullptr)
            this->settingsDialog_->setServerReady(false);
        this->updateStatusLabels();
        this->scheduleReconnect(detail);
        this->updateBoardMonitorTimer();
        this->pollBoardStatus();
    }
    this->updateBoardMonitorTimer();
}

void beamedge::client::MainWindow::onCommandFinished(quint32 requestId,
                                                   const QString &cmd,
                                                   bool ok,
                                                   int error,
                                                   const QString &info,
                                                   const QJsonObject &params)
{
    if (this->closing_)
        return;
    const QString detail = QStringLiteral("%1  cmd=%2  id=%3  error=%4  %5")
                               .arg(ok ? QStringLiteral("OK") : QStringLiteral("FAILED"))
                               .arg(cmd)
                               .arg(requestId)
                               .arg(error)
                               .arg(I18n::englishText(info));
    this->logMessage(QStringLiteral("<- ") + detail);

    if (!ok)
    {
        this->statusBar()->showMessage(I18N("%1 失败: %2").arg(cmd, info), 4000);
        if (cmd == QStringLiteral("ack"))
        {
            this->identityConfirmed_ = false;
            this->setConnectedUi(true);
            this->updateConnectionStatus(I18N("连接失败"));
            this->serverInfoLabel_->clear();
            this->connectSpinnerTimer_->stop();
            this->updateConnectionButtons();
            this->statusBar()->showMessage(
                I18N("服务器身份确认失败: %1").arg(info), 6000);
            this->logMessage(LOG("Server identity confirmation failed: ") + I18n::englishText(info));
            if (this->settingsDialog_ != nullptr)
                this->settingsDialog_->setServerReady(false);
            return;
        }
        if (this->settingsDialog_ != nullptr &&
            (cmd == QStringLiteral("validate_config") ||
             cmd == QStringLiteral("read_algorithm_parameters") ||
             cmd == QStringLiteral("change_algorithm_parameters")))
        {
            this->settingsDialog_->setAlgorithmStatus(I18N("请求失败: ") + info);
        }
        if (cmd == QStringLiteral("change_algorithm_parameters"))
        {
            this->applyParametersPending_ = false;
            this->algorithmSyncAttempted_ = true;
            this->logMessage(LOG("Failed to apply parameters; reloading server parameters"));
            this->sendCommand(QStringLiteral("read_algorithm_parameters"));
        }
        else if (cmd == QStringLiteral("change_beamformer"))
        {
            this->applyBeamformerPending_ = false;
            this->sendCommand(QStringLiteral("get_status"));
        }
        else if (cmd == QStringLiteral("redirect"))
        {
            this->applyRedirectPending_ = false;
        }
        else if (cmd == QStringLiteral("restart_server"))
        {
            this->restartServerPending_ = false;
            this->statusBar()->showMessage(I18N("重启服务器失败: %1").arg(info), 6000);
            this->logMessage(LOG("Server restart request failed: ") + I18n::englishText(info));
            this->updateConnectionButtons();
        }
        else if (cmd == QStringLiteral("start") || cmd == QStringLiteral("stop"))
        {
            this->runCommandPending_ = false;
            this->updateRunButton();
        }
        else if (cmd == QStringLiteral("enable_scan") ||
                 cmd == QStringLiteral("disable_scan"))
        {
            this->scanTogglePending_ = false;
            this->updateScanControlsUi();
        }
        else if (cmd == QStringLiteral("set_power_mode"))
        {
            this->logMessage(QStringLiteral("Set power mode failed: ") + I18n::englishText(info));
            if (this->settingsDialog_ != nullptr)
                this->settingsDialog_->setPowerModeError(I18n::englishText(info));
            this->sendCommand(QStringLiteral("get_status"));
        }
        if ((cmd == QStringLiteral("change_algorithm_parameters") &&
             this->settingsPendingAlgorithmAcks_ > 0) ||
            ((cmd == QStringLiteral("enable_scan") ||
              cmd == QStringLiteral("change_scan_taper")) &&
             this->settingsPendingScanAcks_ > 0))
        {
            this->noteSettingsApplyFailure(info);
        }
        this->updateApplyFeedback();
        return;
    }

    if (cmd == QStringLiteral("read_algorithm_parameters"))
    {
        this->applyAlgorithmParameters(params);
    }
    else if (cmd == QStringLiteral("validate_config"))
    {
        const auto read_number = [&params](const char *key) -> double
        {
            const QJsonValue value = params.value(QString::fromLatin1(key));
            if (value.isDouble())
                return value.toDouble();
            if (value.isString())
            {
                bool ok = false;
                const double parsed = value.toString().toDouble(&ok);
                return ok ? parsed : 0.0;
            }
            return 0.0;
        };
        const double df = read_number("frequency_resolution_hz");
        const double bins = read_number("band_bins");
        const double inference_samples = read_number("inference_frame_samples");
        const QString warnings = params.value(QStringLiteral("warnings")).toString();
        this->logMessage(LOG("Parameter check: df=%1 Hz, about %2 passband bins, inference frame %3 samples")
                             .arg(df, 0, 'f', 3)
                             .arg(bins, 0, 'f', 0)
                             .arg(inference_samples, 0, 'f', 0));
        if (warnings.isEmpty())
        {
            this->statusBar()->showMessage(I18N("参数检查通过"), 5000);
            if (this->settingsDialog_ != nullptr)
                this->settingsDialog_->setAlgorithmStatus(
                    I18N("参数检查通过: df=%1 Hz, 通带约 %2 个频点")
                        .arg(df, 0, 'f', 3)
                        .arg(bins, 0, 'f', 0));
        }
        else
        {
            this->logMessage(LOG("Parameter check warning: ") + warnings);
            this->statusBar()->showMessage(I18N("参数检查通过, 但有警告"), 5000);
            if (this->settingsDialog_ != nullptr)
                this->settingsDialog_->setAlgorithmStatus(
                    I18N("参数检查通过但有警告: ") + warnings);
        }
    }
    else if (cmd == QStringLiteral("get_status"))
    {
        const QString running = params.value(QStringLiteral("running")).toString();
        const QString inference = params.value(QStringLiteral("inference_ready")).toString();
        const QString scan = params.value(QStringLiteral("scan_enabled")).toString();
        const bool was_running = this->deviceRunning_;
        this->deviceRunning_ = running == QStringLiteral("1");
        if (!was_running && this->deviceRunning_)
            this->lastBeamFrameMs_ = QDateTime::currentMSecsSinceEpoch();
        if (!this->deviceRunning_)
            this->dataStalled_ = false;
        this->inferenceReady_ = inference == QStringLiteral("1");
        const bool previous_scan_enabled = this->scanEnabled_;
        this->scanEnabled_ = scan == QStringLiteral("1");
        if (previous_scan_enabled != this->scanEnabled_)
            this->logMessage(QStringLiteral("Scan enabled state: %1")
                                 .arg(this->scanEnabled_ ? QStringLiteral("on")
                                                         : QStringLiteral("off")));
        if (this->scanEnabled_)
            this->mutualExclusionScanOn_ = true;
        if (this->deviceRunning_)
            this->mutualExclusionBfOn_ = true;
        const QString power_mode = params.value(QStringLiteral("power_mode")).toString().trimmed();
        if (!power_mode.isEmpty())
        {
            this->powerMode_ = power_mode;
            this->powerStatusValid_ = true;
        }
        else
        {
            this->powerStatusValid_ = false;
        }
        if (this->settingsDialog_ != nullptr)
            this->settingsDialog_->setPowerStatus(this->powerMode_, this->powerStatusValid_);
        if (this->powerStatusValid_ && this->serverReady() &&
            !this->powerModePreferenceSynced_)
        {
            this->powerModePreferenceSynced_ = true;
            const QString preferred = this->config_.powerMode;
            if (isValidPowerMode(preferred) && preferred != this->powerMode_)
            {
                QJsonObject power_params;
                power_params["mode"] = preferred;
                this->logMessage(QStringLiteral("Restoring saved power mode: %1")
                                     .arg(preferred));
                this->sendCommand(QStringLiteral("set_power_mode"), power_params);
            }
        }
        this->syncMutualExclusionMemory();
        this->applyInferenceMetadata(params);
        const QString reported_beamformer =
            CanonicalBeamformerKey(params.value(QStringLiteral("beamformer")).toString());
        if (!reported_beamformer.isEmpty())
        {
            this->beamformerName_ = reported_beamformer;
            const int index = this->beamformerCombo_->findData(this->beamformerName_);
            if (index >= 0)
                this->beamformerCombo_->setCurrentIndex(index);
            if (this->recordingUi_ && !this->recordingBeamformer_.isEmpty() &&
                reported_beamformer.compare(this->recordingBeamformer_,
                                            Qt::CaseInsensitive) != 0)
            {
                this->logMessage(LOG("Beamformer changed: %1 -> %2; stopping BF recording")
                                     .arg(this->recordingBeamformer_,
                                          reported_beamformer));
                this->statusBar()->showMessage(
                    I18N("波束形成器已切换, 已停止录制"), 5000);
                this->stopRecording(QStringLiteral("beamformer changed"), false);
            }
            if (this->scanRecordingUi_ && !this->scanRecordingBeamformer_.isEmpty() &&
                reported_beamformer.compare(this->scanRecordingBeamformer_,
                                            Qt::CaseInsensitive) != 0)
            {
                this->logMessage(LOG("Beamformer changed: %1 -> %2; stopping scan recording")
                                     .arg(this->scanRecordingBeamformer_,
                                          reported_beamformer));
                this->statusBar()->showMessage(
                    I18N("波束形成器已切换, 已停止扫描录制"), 5000);
                this->stopScanRecording(QStringLiteral("beamformer changed"), false);
            }
        }
        const QString no_bf_channel = params.value(QStringLiteral("no_bf_channel")).toString();
        if (!no_bf_channel.isEmpty())
        {
            this->appliedNoBfChannel_ = no_bf_channel;
            if (!this->applyBeamformerPending_)
                this->noBfChannel_ = no_bf_channel;
            if (auto *combo = static_cast<RoundedComboBox *>(this->beamformerCombo_))
                combo->setSubmenuCurrent(this->noBfChannel_);
            this->updateNoBfChannelDisplay();
        }
        if (this->syncServerScanDefaults_)
        {
            const auto read_int = [&params](const QString &key, int *target) -> bool
            {
                const QJsonValue value = params.value(key);
                bool ok = false;
                int parsed = 0;
                if (value.isDouble())
                {
                    parsed = static_cast<int>(std::llround(value.toDouble()));
                    ok = true;
                }
                else if (value.isString())
                {
                    parsed = value.toString().toInt(&ok);
                }
                if (ok)
                    *target = parsed;
                return ok;
            };
            const auto read_double_value = [&params](const QString &key, double *target) -> bool
            {
                const QJsonValue value = params.value(key);
                bool ok = false;
                double parsed = 0.0;
                if (value.isDouble())
                {
                    parsed = value.toDouble();
                    ok = true;
                }
                else if (value.isString())
                {
                    parsed = value.toString().toDouble(&ok);
                }
                if (ok && std::isfinite(parsed))
                {
                    *target = parsed;
                    return true;
                }
                return false;
            };
            int points = this->config_.scanPointsHalf;
            double alt_min = this->config_.scanAltMinDeg;
            double sidelobe = this->scanTaperSidelobeDb_;
            if (read_int(QStringLiteral("scan_points"), &points) && points > 0)
                this->config_.scanPointsHalf = std::max(1, std::min(points, 10000));
            if (read_double_value(QStringLiteral("scan_alt_min"), &alt_min) && alt_min > 0.0)
                this->config_.scanAltMinDeg = std::max(1.0, std::min(alt_min, 90.0));
            this->config_.scanAlgorithm = QStringLiteral("cbf");
            const QString taper = params.value(QStringLiteral("scan_taper")).toString();
            if (taper == QStringLiteral("chebyshev") || taper == QStringLiteral("none"))
                this->config_.scanTaper = taper;
            if (read_double_value(QStringLiteral("scan_taper_sidelobe_level_db"), &sidelobe) &&
                sidelobe > 0.0)
                this->scanTaperSidelobeDb_ = sidelobe;
            const QString weighting =
                params.value(QStringLiteral("scan_weighting")).toString().trimmed().toUpper();
            if (weighting == QStringLiteral("Z") ||
                weighting == QStringLiteral("A") ||
                weighting == QStringLiteral("B"))
                this->config_.scanWeighting = weighting;
            this->syncServerScanDefaults_ = false;
            QString save_error;
            if (saveAppConfig(this->config_, &save_error))
            {
                this->logMessage(LOG("Read default scan settings from server and saved: points=%1, alt_min=%2 deg, algorithm=%3, taper=%4, weighting=%5")
                                     .arg(this->config_.scanPointsHalf)
                                     .arg(this->config_.scanAltMinDeg, 0, 'f', 1)
                                     .arg(this->config_.scanAlgorithm, this->config_.scanTaper,
                                          this->config_.scanWeighting));
            }
            else
            {
                this->logMessage(LOG("Read default scan settings from server: points=%1, alt_min=%2 deg, algorithm=%3, taper=%4, weighting=%5; save failed: %6")
                                     .arg(this->config_.scanPointsHalf)
                                     .arg(this->config_.scanAltMinDeg, 0, 'f', 1)
                                     .arg(this->config_.scanAlgorithm, this->config_.scanTaper,
                                          this->config_.scanWeighting, save_error));
            }
            if (this->settingsDialog_ != nullptr)
            {
                this->settingsDialog_->setScanSettings(this->config_.scanPointsHalf,
                                                       this->config_.scanAltMinDeg,
                                                       this->config_.scanAlgorithm,
                                                       this->config_.scanTaper,
                                                       this->config_.scanWeighting);
            }
        }
        this->updateScanControlsUi();
        this->updateApplyFeedback();
        this->updateStatusLabels();
    }
    else if (cmd == QStringLiteral("ack"))
    {
        const QString protocol = params.value(QStringLiteral("protocol_version")).toString();
        const QString version = params.value(QStringLiteral("server_version")).toString();
        this->serverVersion_ = version;
        this->serverProtocol_ = protocol;
        this->identityConfirmed_ = true;
        if (this->deviceManagementPanel_ != nullptr)
        {
            this->deviceManagementPanel_->setServerVersion(version);
            this->deviceManagementPanel_->refreshDeviceData();
        }
        this->setConnectedUi(true);
        this->updateConnectionStatus(I18N("已连接"));
        this->updateConnectSpinnerState();
        this->updateStatusLabels();
        this->statusBar()->showMessage(I18N("服务器身份已确认"), 4000);
        if (this->settingsDialog_ != nullptr)
            this->settingsDialog_->setServerReady(true);
        this->logMessage(LOG("Server identity confirmed: %1, protocol %2")
                             .arg(version.isEmpty() ? LOG("Unknown") : version, protocol));
        this->serverInfoLabel_->setText(I18N("服务器: %1").arg(
            version.isEmpty() ? I18N("未知") : version));
        this->updateBoardMonitorTimer();
        this->applyInferenceMetadata(params);
        const QJsonObject limits = params.value(QStringLiteral("limits")).toObject();
        if (!limits.isEmpty())
        {
            this->serverLimits_ = parseServerLimits(limits);
            this->applyServerLimits();
            this->logMessage(LOG("Server capabilities: fs %1..%2 Hz, FFT %3, FIR %4, DMA %5, max scan points %6")
                                 .arg(this->serverLimits_.minSamplingFrequencyHz, 0, 'f', 1)
                                 .arg(this->serverLimits_.maxSamplingFrequencyHz, 0, 'f', 1)
                                 .arg(this->serverLimits_.fftPoints)
                                 .arg(this->serverLimits_.firLength)
                                 .arg(this->serverLimits_.dmaBufferPoints)
                                 .arg(this->serverLimits_.maxScanPoints));
        }
        else
        {
            this->serverLimits_ = ServerLimits();
            this->applyServerLimits();
            this->logMessage(LOG("Server did not provide capability limits; using default ranges"));
        }
        this->sendCommand(QStringLiteral("read_algorithm_parameters"));
        this->sendCommand(QStringLiteral("get_status"));
    }
    else if (cmd == QStringLiteral("change_algorithm_parameters"))
    {
        this->appliedAlgorithmValues_ = this->pendingAlgorithmValues_;
        this->appliedAlgorithmValid_ = true;
        this->applyParametersPending_ = false;
        this->algorithmSyncAttempted_ = true;
        if (this->settingsPendingAlgorithmAcks_ > 0)
            --this->settingsPendingAlgorithmAcks_;
        this->updateApplyFeedback();
    }
    else if (cmd == QStringLiteral("change_beamformer"))
    {
        this->appliedBeamformer_ = this->pendingBeamformer_;
        if (this->pendingBeamformer_ == QStringLiteral("no_bf"))
        {
            QString channel = params.value(QStringLiteral("channel")).toString();
            if (channel.isEmpty())
                channel = this->pendingNoBfChannel_;
            if (channel.isEmpty())
                channel = this->noBfChannel_;
            if (channel.isEmpty())
                channel = QStringLiteral("A1");
            this->appliedNoBfChannel_ = channel;
            this->noBfChannel_ = channel;
            if (auto *combo = static_cast<RoundedComboBox *>(this->beamformerCombo_))
                combo->setSubmenuCurrent(channel);
            this->updateNoBfChannelDisplay();
        }
        this->appliedBeamformerValid_ = true;
        this->applyBeamformerPending_ = false;
        this->updateApplyFeedback();
    }
    else if (cmd == QStringLiteral("redirect"))
    {
        this->appliedAltDeg_ = this->pendingAltDeg_;
        this->appliedAzDeg_ = this->pendingAzDeg_;
        this->appliedRedirectValid_ = true;
        this->applyRedirectPending_ = false;
        this->updateApplyFeedback();
    }
    else if (cmd == QStringLiteral("change_scan_taper"))
    {
        if (this->settingsPendingScanAcks_ > 0)
            --this->settingsPendingScanAcks_;
        const QString taper = params.value(QStringLiteral("taper")).toString();
        if (!taper.isEmpty() && taper != this->config_.scanTaper)
        {
            this->config_.scanTaper = taper;
            this->logMessage(LOG("Server scan taper synced to %1").arg(taper));
        }
        const QJsonValue sidelobe_value = params.value(QStringLiteral("sidelobe_level_db"));
        bool sidelobe_ok = false;
        const double sidelobe = sidelobe_value.isString()
                                    ? sidelobe_value.toString().toDouble(&sidelobe_ok)
                                    : (sidelobe_value.isDouble() ? (sidelobe_ok = true, sidelobe_value.toDouble()) : 0.0);
        if (sidelobe_ok && sidelobe > 0.0)
            this->scanTaperSidelobeDb_ = sidelobe;
    }
    else if (cmd == QStringLiteral("enable_scan"))
    {
        this->scanTogglePending_ = false;
        if (this->settingsPendingScanAcks_ > 0)
            --this->settingsPendingScanAcks_;
    }
    else if (cmd == QStringLiteral("disable_scan"))
    {
        this->scanTogglePending_ = false;
    }
    else if (cmd == QStringLiteral("set_power_mode"))
    {
        const QString mode = params.value(QStringLiteral("mode")).toString().trimmed();
        this->powerModePreferenceSynced_ = true;
        this->logMessage(QStringLiteral("Power mode applied: %1")
                             .arg(mode.isEmpty() ? QStringLiteral("-") : mode));
        if (isValidPowerMode(mode) && mode != this->config_.powerMode)
        {
            AppConfig updated = this->config_;
            updated.powerMode = mode;
            QString save_error;
            if (saveAppConfig(updated, &save_error))
            {
                this->config_ = updated;
                this->logMessage(QStringLiteral("Saved power mode: %1").arg(mode));
            }
            else
            {
                this->logMessage(QStringLiteral("Failed to save power mode: ") +
                                 I18n::englishText(save_error));
            }
        }
    }
    else if (cmd == QStringLiteral("restart_server"))
    {
        this->statusBar()->showMessage(I18N("服务器正在重启, 等待重新连接..."), 6000);
        this->logMessage(LOG("Server is restarting; waiting to reconnect..."));
        this->updateConnectionButtons();
    }
    else if (cmd == QStringLiteral("start") || cmd == QStringLiteral("stop"))
    {
        this->deviceRunning_ = cmd == QStringLiteral("start");
        this->runCommandPending_ = false;
        this->updateStatusLabels();
    }

    if (this->settingsApplyActive_)
        this->finishSettingsApply();

    if (cmd == QStringLiteral("start") || cmd == QStringLiteral("stop") ||
        cmd == QStringLiteral("reset") || cmd == QStringLiteral("change_beamformer") ||
        cmd == QStringLiteral("redirect") || cmd == QStringLiteral("enable_scan") ||
        cmd == QStringLiteral("disable_scan") || cmd == QStringLiteral("set_power_mode"))
    {
        this->sendCommand(QStringLiteral("get_status"));
    }
    else if (cmd == QStringLiteral("change_algorithm_parameters"))
    {
        this->sendCommand(QStringLiteral("read_algorithm_parameters"));
        this->sendCommand(QStringLiteral("get_status"));
    }
}

void beamedge::client::MainWindow::onProtocolError(const QString &detail)
{
    this->logMessage(LOG("Protocol/network error: ") + I18n::englishText(detail));
    this->statusBar()->showMessage(detail, 5000);
}

void beamedge::client::MainWindow::onDataTimer()
{
    if (this->closing_)
        return;
    QVector<BeamFrame> frames;
    const int count = this->beamQueue_->drain(&frames, 128);
    if (count > 0)
    {
        this->lastBeamFrameMs_ = QDateTime::currentMSecsSinceEpoch();
        const double old_rate = this->waveformBuffer_.sampleRateHz();
        for (const BeamFrame &frame : frames)
        {
            if (frame.sampleRateHz() > 0.0)
                this->waveformBuffer_.append(frame);
            if (this->lastBeamSequence_ >= 0 && frame.sequence > static_cast<quint32>(this->lastBeamSequence_ + 1))
                this->sequenceDropped_ += static_cast<quint64>(frame.sequence - this->lastBeamSequence_ - 1);
            this->lastBeamSequence_ = frame.sequence;
            ++this->framesSinceStatus_;
        }
        if (!this->playbackActive_)
        {
            if (!std::isfinite(old_rate) || old_rate != this->waveformBuffer_.sampleRateHz())
            {
                this->waveformWidget_->setViewWindowSeconds(this->windowSecondsSpin_->value());
                this->waveformWidget_->resetView();
            }
            this->waveformWidget_->update();
        }
    }

    ScanFrame latest_scan;
    if (this->scanQueue_->takeLatest(&latest_scan))
    {
        if (this->lastScanSequence_ >= 0 &&
            latest_scan.sequence > static_cast<quint32>(this->lastScanSequence_ + 1))
            this->sequenceDropped_ += static_cast<quint64>(latest_scan.sequence -
                                                           static_cast<quint32>(this->lastScanSequence_ + 1));
        this->lastScanSequence_ = latest_scan.sequence;
        this->latestScan_ = latest_scan;
        this->hasScan_ = true;
        if (!this->scanPlaybackActive_)
            this->hemisphereWidget_->setScanFrame(this->latestScan_);
    }

    InferenceFrame latest_inference;
    if (this->inferenceQueue_->takeLatest(&latest_inference))
    {
        if (this->lastInferenceSequence_ >= 0 &&
            latest_inference.sequence > static_cast<quint64>(this->lastInferenceSequence_ + 1))
            this->sequenceDropped_ += latest_inference.sequence -
                                      static_cast<quint64>(this->lastInferenceSequence_ + 1);
        this->lastInferenceSequence_ = static_cast<qint64>(latest_inference.sequence);
        this->latestInference_ = latest_inference;
        this->hasInference_ = !this->latestInference_.values.isEmpty();
        if (this->hasInference_)
        {
            this->faultValid_ = true;
            this->faultIdentity_ = inferenceArgMax(this->latestInference_.values);
            this->inferenceReady_ = true;
            if (this->inferenceTensorLength_ > 0 &&
                this->latestInference_.values.size() != this->inferenceTensorLength_ &&
                this->lastInferenceWarnLength_ != this->latestInference_.values.size())
            {
                this->lastInferenceWarnLength_ = this->latestInference_.values.size();
                this->logMessage(LOG("Inference tensor length %1 does not match ack value %2")
                                     .arg(this->latestInference_.values.size())
                                     .arg(this->inferenceTensorLength_));
            }
            this->inferenceBarWidget_->setInferenceFrame(this->latestInference_);
        }
        else
        {
            this->faultValid_ = false;
            this->faultIdentity_ = -1;
            this->inferenceBarWidget_->clear();
        }
    }

    if (this->spectrumCard_ != nullptr && this->spectrumCard_->isVisible())
    {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - this->lastSpectrumUpdateMs_ >= 250)
        {
            this->lastSpectrumUpdateMs_ = now;
            this->updateSpectrum();
        }
    }
}

void beamedge::client::MainWindow::onStatusTimer()
{
    if (this->closing_)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 elapsed = std::max<qint64>(1, now - this->statusWindowStartMs_);
    const double rate = this->framesSinceStatus_ * 1000.0 / elapsed;
    this->framesSinceStatus_ = 0;
    this->statusWindowStartMs_ = now;

    const quint64 scan_frames = this->scanQueue_ != nullptr ? this->scanQueue_->pushed() : 0;
    const quint64 scan_delta = scan_frames >= this->lastScanFrames_
                                   ? scan_frames - this->lastScanFrames_
                                   : 0;
    this->lastScanFrames_ = scan_frames;
    const double scan_rate = scan_delta * 1000.0 / elapsed;
    if (this->scanRateLabel_ != nullptr)
    {
        this->scanRateLabel_->setText(
            this->connected_ ? I18N("扫描帧率: %1 Hz").arg(scan_rate, 0, 'f', 1)
                             : I18N("扫描帧率: -"));
    }

    const quint64 rx = this->client_ != nullptr ? this->client_->receivedBytes() : 0;
    this->dataStatusLabel_->setText(
        I18N("接收: %1 fps | 字节 %2")
            .arg(rate, 0, 'f', 1)
            .arg(rx));
    this->maybeFinishRecording();
    this->updateRecordingUi();
    this->maybeFinishScanRecording();
    this->updateScanRecordingUi();
    this->updateSaveStatusUi();
    this->updateDataWatchdog(now);
    this->updateDiskStatus(now);
    if ((this->recordingUi_ || this->scanRecordingUi_) &&
        now - this->lastDiskCheckMs_ >= 5000)
    {
        this->lastDiskCheckMs_ = now;
        const QString directory = this->recordingDirectoryPath();
        QStorageInfo storage(directory);
        if (storage.isValid() && storage.isReady())
        {
            const qint64 available = storage.bytesAvailable();
            constexpr qint64 kMinimumRecordingBytes = 100LL * 1024 * 1024;
            if (available < kMinimumRecordingBytes)
            {
                this->logMessage(LOG("Recording disk has only %1 MB free; stopping recording")
                                     .arg(available / (1024.0 * 1024.0), 0, 'f', 1));
                const bool had_bf = this->recordingUi_;
                const bool had_scan = this->scanRecordingUi_;
                if (had_bf)
                    this->stopRecording(QStringLiteral("low disk space"), !had_scan);
                if (had_scan)
                    this->stopScanRecording(QStringLiteral("low disk space"), true);
            }
        }
    }
    this->updateStatusLabels();
}

void beamedge::client::MainWindow::onApplyAlgorithmFromMain()
{
    if (this->recordingUi_ || this->scanRecordingUi_)
    {
        this->logMessage(LOG("Cannot change the sample rate or algorithm parameters while recording"));
        this->statusBar()->showMessage(
            I18N("录制中不可修改采样率或算法参数, 请先停止录制."), 4000);
        this->updateApplyFeedback();
        return;
    }
    AlgorithmValues values = this->algorithmValues_;
    values.samplingFrequency = this->fsSpin_->value();
    QString error;
    QString english_error;
    if (!this->validateAlgorithmValues(values, &error, &english_error))
    {
        this->logMessage(LOG("Algorithm parameters not applied: ") + english_error);
        this->statusBar()->showMessage(error, 5000);
        return;
    }
    this->algorithmValues_ = values;
    this->setConfigAlgorithmValues(values);
    this->saveConfigWithErrorLog(LOG("Algorithm parameters"));
    if (!this->serverReady())
    {
        this->logMessage(LOG("Server identity not confirmed; algorithm parameters saved to the local configuration"));
        this->updateApplyFeedback();
        return;
    }
    this->pendingAlgorithmValues_ = values;
    this->applyParametersPending_ = true;
    this->algorithmSyncAttempted_ = true;
    this->updateApplyFeedback();
    this->sendCommand(QStringLiteral("change_algorithm_parameters"),
                      this->algorithmParameters(values));
    this->logMessage(LOG("Algorithm parameters sent; waiting for the server to restart the beamformer"));
}

void beamedge::client::MainWindow::onApplyBeamformer()
{
    if (!this->serverReady())
        return;
    if (this->recordingUi_ || this->scanRecordingUi_)
    {
        this->logMessage(LOG("Cannot change the beamformer while recording"));
        this->statusBar()->showMessage(
            I18N("录制中不可切换波束形成器, 请先停止录制."), 4000);
        this->updateApplyFeedback();
        return;
    }
    this->pendingBeamformer_ = this->beamformerCombo_->currentData().toString();
    this->applyBeamformerPending_ = true;
    QJsonObject params;
    params["beamformer"] = this->pendingBeamformer_;
    if (this->pendingBeamformer_ == QStringLiteral("no_bf"))
    {
        if (this->noBfChannel_.isEmpty())
            this->noBfChannel_ = QStringLiteral("A1");
        this->pendingNoBfChannel_ = this->noBfChannel_;
        params["channel"] = this->pendingNoBfChannel_;
    }
    this->updateApplyFeedback();
    this->sendCommand(QStringLiteral("change_beamformer"), params);
}

void beamedge::client::MainWindow::onStart()
{
    if (!this->serverReady() || this->runCommandPending_)
        return;
    if (this->recordingUi_ && this->deviceRunning_)
    {
        this->logMessage(LOG("Cannot stop or restart the beamformer while recording"));
        this->statusBar()->showMessage(
            I18N("录制中不可停止或重启波束形成器, 请先停止录制."), 4000);
        return;
    }
    if (this->tabs_ != nullptr && this->tabs_->currentIndex() == 0)
        this->mutualExclusionBfOn_ = true;
    this->runCommandPending_ = true;
    this->updateRunButton();
    this->sendCommand(QStringLiteral("start"));
}

void beamedge::client::MainWindow::onStop()
{
    if (!this->serverReady() || this->runCommandPending_)
        return;
    if (this->recordingUi_)
    {
        this->logMessage(LOG("Cannot stop or restart the beamformer while recording"));
        this->statusBar()->showMessage(
            I18N("录制中不可停止或重启波束形成器, 请先停止录制."), 4000);
        this->updateRunButton();
        return;
    }
    if (this->tabs_ != nullptr && this->tabs_->currentIndex() == 0)
        this->mutualExclusionBfOn_ = false;
    this->runCommandPending_ = true;
    this->updateRunButton();
    this->sendCommand(QStringLiteral("stop"));
}

void beamedge::client::MainWindow::onRunButtonClicked()
{
    if (this->deviceRunning_)
        this->onStop();
    else
        this->onStart();
}

void beamedge::client::MainWindow::onReset()
{
    if (!this->serverReady())
        return;
    if (this->recordingUi_ || this->scanRecordingUi_)
    {
        this->logMessage(LOG("Cannot stop or restart the beamformer while recording"));
        this->statusBar()->showMessage(
            I18N("录制中不可停止或重启波束形成器, 请先停止录制."), 4000);
        this->updateApplyFeedback();
        return;
    }
    this->sendCommand(QStringLiteral("reset"));
}

void beamedge::client::MainWindow::onApplyRedirect()
{
    if (!this->serverReady())
        return;
    this->pendingAltDeg_ = this->altSpin_->value();
    this->pendingAzDeg_ = this->azSpin_->value();
    this->applyRedirectPending_ = true;
    this->updateApplyFeedback();
    QJsonObject params;
    params["alt"] = this->numberString(this->pendingAltDeg_);
    params["az"] = this->numberString(this->pendingAzDeg_);
    this->hemisphereWidget_->setBeamDirection(this->pendingAltDeg_, this->pendingAzDeg_);
    this->sendCommand(QStringLiteral("redirect"), params);
}

void beamedge::client::MainWindow::sendChangeScanTaperCommand(const QString &reason)
{
    const double sidelobe_db =
        this->scanTaperSidelobeDb_ > 0.0 ? this->scanTaperSidelobeDb_
                                         : defaultScanTaperSidelobeDb();
    QJsonObject params;
    params["taper"] = this->config_.scanTaper;
    params["sidelobe_level_db"] = QString::number(sidelobe_db, 'f', 1);
    this->logMessage(LOG("Set scan taper (%1): taper=%2, sidelobe=%3 dB")
                         .arg(reason, this->config_.scanTaper)
                         .arg(sidelobe_db, 0, 'f', 1));
    this->sendCommand(QStringLiteral("change_scan_taper"), params);
}

void beamedge::client::MainWindow::sendEnableScanCommand(const QString &reason)
{
    const int max_points = std::max(1, this->serverLimits_.maxScanPoints);
    const int points = std::max(1, std::min(this->config_.scanPointsHalf, max_points));
    const double min_alt =
        std::max(1.0, std::min(this->serverLimits_.minScanAltDeg, 90.0));
    const double alt_min = std::max(min_alt, std::min(this->config_.scanAltMinDeg, 90.0));
    if (points != this->config_.scanPointsHalf)
        this->logMessage(LOG("Scan points adjusted to the server limit: %1").arg(points));
    if (alt_min != this->config_.scanAltMinDeg)
        this->logMessage(LOG("Scan min elevation adjusted to server lower bound %1 deg")
                             .arg(alt_min, 0, 'f', 1));
    QJsonObject params;
    params["points"] = QString::number(points);
    params["alt_min"] = this->numberString(alt_min);
    params["algorithm"] = QStringLiteral("cbf");
    params["weighting"] = this->config_.scanWeighting;
    this->logMessage(LOG("Enabling scan (%1): algorithm=cbf, points=%2, alt_min=%3 deg, weighting=%4")
                         .arg(reason)
                         .arg(points)
                         .arg(alt_min, 0, 'f', 1)
                         .arg(this->config_.scanWeighting));
    this->sendCommand(QStringLiteral("enable_scan"), params);
}

void beamedge::client::MainWindow::onScanToggleClicked()
{
    if (!this->serverReady())
        return;
    const bool desired = this->scanToggleButton_ != nullptr
                             ? this->scanToggleButton_->isChecked()
                             : !this->scanEnabled_;
    this->scanTogglePending_ = true;
    this->scanToggleDesired_ = desired;
    if (this->tabs_ != nullptr && this->tabs_->currentIndex() == 1)
        this->mutualExclusionScanOn_ = desired;
    if (!desired)
        this->sendCommand(QStringLiteral("disable_scan"));
    else
    {
        this->sendChangeScanTaperCommand(QStringLiteral("user enabled"));
        this->sendEnableScanCommand(QStringLiteral("user enabled"));
    }
}

void beamedge::client::MainWindow::onRecordClicked()
{
    if (this->recordingFinalizing_)
    {
        this->logMessage(LOG("The recording file is still saving; please wait"));
        return;
    }
    if (this->recordingUi_)
    {
        this->stopRecording(QStringLiteral("user stopped"), true);
        return;
    }
    if (!this->serverReady())
    {
        this->logMessage(LOG("Server identity not confirmed; cannot record"));
        return;
    }

    const QString directory = this->recordingDirectoryPath();
    if (!QDir().mkpath(directory))
    {
        const QString message = I18N("无法创建录制目录: ") + directory;
        this->logMessage(LOG("Cannot create recording directory: ") + directory);
        QMessageBox::warning(this, I18N("录制"), message);
        return;
    }
    if (this->config_.recordingDirectory != directory)
    {
        this->config_.recordingDirectory = directory;
        QString config_error;
        if (!saveAppConfig(this->config_, &config_error))
            this->logMessage(LOG("Failed to save recording directory: ") + config_error);
    }
    if (!this->hasRecordingDiskSpace(512LL * 1024 * 1024, true))
        return;

    const int index = nextRecordingIndex(directory, this->taskId_, this->nextRecordingIndex_);
    const QString path = recordingFilePath(directory, this->taskId_, index);
    const QString beamformer = this->activeBeamformerKey();
    const QString beamformer_channel = this->activeNoBfChannel();
    if (!beamformer.isEmpty() && this->beamformerCombo_ != nullptr)
    {
        const int combo_index = this->beamformerCombo_->findData(beamformer);
        if (combo_index >= 0 && combo_index != this->beamformerCombo_->currentIndex())
        {
            const QSignalBlocker blocker(this->beamformerCombo_);
            this->beamformerCombo_->setCurrentIndex(combo_index);
        }
    }
    this->recordingBeamformer_ = beamformer;
    this->recordingBeamformerChannel_ = beamformer_channel;
    const QJsonObject metadata = this->recordingMetadata(index);
    const int bits = this->config_.recordingBitDepth == 32 ? 32 : 16;
    if (!this->recorder_->start(path, metadata, 0, bits))
    {
        this->recordingBeamformer_.clear();
        this->recordingBeamformerChannel_.clear();
        const QString message = I18N("录制启动失败: ") + this->recorder_->lastError();
        this->logMessage(LOG("Failed to start recording: ") + this->recorder_->lastError());
        QMessageBox::warning(this, I18N("录制"), message);
        return;
    }

    this->nextRecordingIndex_ = index + 1;
    this->currentRecordingPath_ = path;
    this->lastRecordingPath_.clear();
    this->recordingUi_ = true;
    this->recordingFinalizing_ = false;
    this->recordingFinalizeFrames_ = 0;
    this->recordingStartedMs_ = QDateTime::currentMSecsSinceEpoch();
    this->logMessage(LOG("Started BF waveform recording: %1 (task%2, id%3, %4 bit, beamformer=%5)")
                         .arg(path, this->taskId_)
                         .arg(index)
                         .arg(bits)
                         .arg(I18n::englishText(BeamformerDisplayText(beamformer, beamformer_channel))));
    this->updateRecordingUi();
}

void beamedge::client::MainWindow::onOpenMediaFile()
{
    QString start_dir = this->recordingDirectoryPath();
    if (start_dir.isEmpty() || !QDir(start_dir).exists())
        start_dir = QDir::homePath();

    const QString path = QFileDialog::getOpenFileName(
        this, I18N("打开回放"), start_dir,
        I18N("BeamEdge 录制 (*.ebf *.escn *.part);;所有文件 (*)"));
    if (path.isEmpty())
        return;

    const QString suffix = QFileInfo(path).completeSuffix().toLower();
    if (suffix == QStringLiteral("escn") || suffix == QStringLiteral("escn.part"))
        this->openScanPlayback(path);
    else if (suffix == QStringLiteral("ebf") || suffix == QStringLiteral("ebf.part"))
        this->openPlayback(path);
    else
        QMessageBox::warning(this, I18N("打开回放"),
                             I18N("无法识别录制类型, 请选择 .ebf 或 .escn 文件."));
}

void beamedge::client::MainWindow::onOpenPlayback()
{
    QString start_dir = this->recordingDirectoryPath();
    if (start_dir.isEmpty() || !QDir(start_dir).exists())
        start_dir = QDir::homePath();

    const QString path = QFileDialog::getOpenFileName(
        this, I18N("打开回放"), start_dir,
        I18N("BeamEdge BF 录制 (*.ebf *.part);;所有文件 (*)"));
    if (!path.isEmpty())
        this->loadPlaybackFile(path);
}

bool beamedge::client::MainWindow::loadPlaybackFile(const QString &path)
{
    EbfReader reader;
    QString error;
    if (!reader.open(path, &error))
    {
        this->logMessage(LOG("Playback failed: ") + error);
        QMessageBox::warning(this, I18N("打开回放"), error);
        return false;
    }

    const qint64 file_size = reader.fileSize();
    if (file_size > 512LL * 1024 * 1024)
    {
        const auto answer = QMessageBox::question(
            this, I18N("打开回放"),
            I18N("文件约 %1 MB,回放需要相近的内存.是否继续?")
                .arg(file_size / (1024.0 * 1024.0), 0, 'f', 1));
        if (answer != QMessageBox::Yes)
            return false;
    }

    BeamFrame first;
    EbfReader::Result read_result = reader.next(&first, &error);
    if (read_result == EbfReader::Result::Error)
    {
        this->logMessage(LOG("Playback failed: ") + error);
        QMessageBox::warning(this, I18N("打开回放"), error);
        return false;
    }
    if (read_result == EbfReader::Result::End)
    {
        const QString message = I18N("文件中没有 BF 数据");
        this->logMessage(LOG("Playback failed: ") + I18n::englishText(message));
        QMessageBox::warning(this, I18N("打开回放"), message);
        return false;
    }

    double sample_rate_hz = first.sampleRateHz();
    if (sample_rate_hz <= 0.0)
    {
        const double metadata_rate = reader.metadata().value(QStringLiteral("sample_rate_millihz")).toDouble() / 1000.0;
        if (metadata_rate > 0.0)
            sample_rate_hz = metadata_rate;
    }
    if (sample_rate_hz <= 0.0)
    {
        const QString message = I18N("无法确定采样率");
        this->logMessage(LOG("Playback failed: ") + I18n::englishText(message));
        QMessageBox::warning(this, I18N("打开回放"), message);
        return false;
    }

    const int bytes_per_sample = reader.bitsPerSample() == 16 ? 2 : 4;
    const qint64 capacity = file_size / bytes_per_sample + 1024;
    if (capacity > std::numeric_limits<int>::max())
    {
        const QString message = I18N("文件过大,无法载入回放");
        this->logMessage(LOG("Playback failed: ") + I18n::englishText(message));
        QMessageBox::warning(this, I18N("打开回放"), message);
        return false;
    }

    WaveformBuffer loaded;
    if (!loaded.configureSamples(sample_rate_hz, capacity))
    {
        const QString message = I18N("创建回放波形缓存失败");
        this->logMessage(LOG("Playback failed: ") + I18n::englishText(message));
        QMessageBox::warning(this, I18N("打开回放"), message);
        return false;
    }

    QProgressDialog progress(I18N("正在载入回放..."), I18N("取消"), 0, 1000, this);
    progress.setWindowTitle(I18N("打开回放"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.setValue(0);

    quint64 frames = 0;
    quint64 skipped = 0;
    const auto append_frame = [&](const BeamFrame &frame)
    {
        if (frame.samples.isEmpty())
            return;
        if (frame.sampleRateMilliHz != 0 &&
            std::abs(frame.sampleRateHz() - sample_rate_hz) > 1e-6)
        {
            ++skipped;
            return;
        }
        if (loaded.append(frame))
            ++frames;
    };

    append_frame(first);
    BeamFrame frame;
    int since_progress = 0;
    while ((read_result = reader.next(&frame, &error)) == EbfReader::Result::Frame)
    {
        append_frame(frame);
        if (++since_progress >= 200)
        {
            const qint64 total_bytes = std::max<qint64>(1, reader.fileSize());
            progress.setValue(static_cast<int>(
                std::min<qint64>(1000, reader.position() * 1000 / total_bytes)));
            QCoreApplication::processEvents();
            if (progress.wasCanceled())
            {
                this->logMessage(LOG("Playback load cancelled"));
                return false;
            }
            since_progress = 0;
        }
    }
    progress.setValue(1000);
    if (read_result == EbfReader::Result::Error)
    {
        this->logMessage(LOG("Playback failed: ") + error);
        QMessageBox::warning(this, I18N("打开回放"), error);
        return false;
    }
    if (loaded.totalSamples() <= 0)
    {
        const QString message = I18N("文件中没有可显示的 BF 数据");
        this->logMessage(LOG("Playback failed: ") + I18n::englishText(message));
        QMessageBox::warning(this, I18N("打开回放"), message);
        return false;
    }

    const double duration_s = static_cast<double>(loaded.totalSamples()) / sample_rate_hz;
    this->logMessage(LOG("Playback loaded: %1 | %2 frames | %3 samples | %4 s | fs=%5 Hz")
                         .arg(path)
                         .arg(frames)
                         .arg(loaded.totalSamples())
                         .arg(duration_s, 0, 'f', 3)
                         .arg(sample_rate_hz, 0, 'f', 3));
    const EbfStatistics &statistics = reader.statistics();
    if (statistics.bitsPerSample == 16)
    {
        if (statistics.hasQuantizationStats)
        {
            this->logMessage(
                LOG("Playback samples: 16-bit symmetric, global min=%1, max=%2, scale=%3")
                    .arg(statistics.minSample)
                    .arg(statistics.maxSample)
                    .arg(statistics.quantizationScale, 0, 'g', 8));
        }
        else
        {
            this->logMessage(LOG("Playback samples: 16-bit symmetric (no footer, no global stats)"));
        }
    }
    else
    {
        this->logMessage(LOG("Playback samples: 32-bit Q16.16"));
    }
    if (statistics.truncated)
        this->logMessage(LOG("Playback file ends unexpectedly; loaded the complete frames"));
    if (!statistics.hasFooter)
        this->logMessage(LOG("Playback file has no footer; the recording may not have stopped cleanly"));
    if (skipped > 0)
        this->logMessage(LOG("Playback skipped %1 frame(s) with a different sample rate").arg(skipped));

    this->playbackSpectrumMaxHz_ = 0.0;
    const QJsonObject metadata = reader.metadata();
    this->playbackBeamformerKey_ = MetadataBeamformerKey(metadata);
    this->playbackBeamformerChannel_ = MetadataBeamformerChannel(metadata);
    this->logMessage(LOG("Playback beamformer: %1")
                         .arg(I18n::englishText(BeamformerDisplayText(
                             this->playbackBeamformerKey_,
                             this->playbackBeamformerChannel_))));
    double calibration_gain = 1.0;
    double calibration_sensitivity = 0.0;
    bool gain_from_file = ReadJsonDouble(metadata, QStringLiteral("op_amp_gain"), &calibration_gain) ||
                          ReadJsonDouble(metadata, QStringLiteral("op-amp-gain"), &calibration_gain);
    if (!(calibration_gain > 0.0))
        gain_from_file = false;
    bool sensitivity_from_file =
        ReadJsonDouble(metadata, QStringLiteral("sensitivity_at_1khz_db"), &calibration_sensitivity) ||
        ReadJsonDouble(metadata, QStringLiteral("sensitivity-at-1kHz-dB"), &calibration_sensitivity);
    if (!sensitivity_from_file)
        calibration_sensitivity = 0.0;
    if (!gain_from_file)
        calibration_gain = (this->opAmpGainValid_ && this->opAmpGain_ > 0.0) ? this->opAmpGain_ : 1.0;
    if (!sensitivity_from_file)
        calibration_sensitivity = this->sensitivityValid_ ? this->sensitivityAt1kHzDb_ : 0.0;
    this->playbackOpAmpGain_ = calibration_gain;
    this->playbackSensitivityDb_ = calibration_sensitivity;
    this->logMessage(LOG("Playback calibration: op-amp gain=%1, sensitivity=%2 dB (%3)")
                         .arg(this->playbackOpAmpGain_, 0, 'g', 8)
                         .arg(this->playbackSensitivityDb_, 0, 'f', 2)
                         .arg(gain_from_file && sensitivity_from_file
                                  ? LOG("from file")
                                  : LOG("partly from current server/defaults")));
    const QJsonObject algorithm_metadata = metadata.value(QStringLiteral("algorithm")).toObject();
    double lower_hz = 0.0;
    double upper_hz = 0.0;
    const bool lower_ok = ReadJsonDouble(algorithm_metadata, QStringLiteral("lower_frequency"), &lower_hz) &&
                          lower_hz >= 0.0;
    const bool upper_ok = ReadJsonDouble(algorithm_metadata, QStringLiteral("upper_frequency"), &upper_hz) &&
                          upper_hz > 0.0;
    this->playbackLowerFrequencyHz_ = lower_ok ? lower_hz : 0.0;
    this->playbackUpperFrequencyHz_ = upper_ok ? upper_hz : 0.0;
    this->playbackBandwidthValid_ = lower_ok && upper_ok && upper_hz > lower_hz;
    if (upper_ok)
        this->playbackSpectrumMaxHz_ = upper_hz;

    this->pausePlayback();
    this->playbackBuffer_ = std::move(loaded);
    this->playbackPath_ = path;
    this->playbackTotalSamples_ = this->playbackBuffer_.totalSamples();
    this->playbackSampleRateHz_ = sample_rate_hz;
    this->playheadSample_ = 0;
    this->playbackActive_ = true;
    this->enterPlayback();
    return true;
}

void beamedge::client::MainWindow::enterPlayback()
{
    this->playbackRangeActive_ = false;
    this->playbackRangeStart_ = 0;
    this->playbackRangeEnd_ = 0;
    this->playbackBar_->setVisible(true);
    if (this->playbackInfoBar_ != nullptr)
        this->playbackInfoBar_->setVisible(true);
    if (this->playbackExportButton_ != nullptr)
        this->playbackExportButton_->setVisible(true);
    if (this->playbackCloseButton_ != nullptr)
        this->playbackCloseButton_->setVisible(true);
    this->updatePlaybackInfoBar();
    {
        const QSignalBlocker resample_blocker(this->spectrumResampleButton_);
        const QSignalBlocker spin_blocker(this->spectrumResampleSpin_);
        this->spectrumResampleButton_->setChecked(false);
        this->spectrumResampleButton_->setText(I18N("开启重采样"));
        this->spectrumResampleSpin_->setValue(
            this->playbackSampleRateHz_ > 0.0 ? this->playbackSampleRateHz_ : 50000.0);
        this->spectrumResampleSpin_->setEnabled(false);
        this->spectrumResampleApplyButton_->setEnabled(false);
        this->spectrumResampleRateHz_ = 0.0;
        SetButtonAccent(this->spectrumResampleButton_, false);
        SetButtonAccent(this->spectrumResampleMenuButton_, false);
        SetButtonIcon(this->spectrumResampleMenuButton_, QStringLiteral("resample"),
                      kIconIdle);
    }
    this->updateSpectrumResampleApplyState();
    this->updateSpectrumControls();
    this->waveformWidget_->setBuffer(&this->playbackBuffer_);
    this->waveformWidget_->setSelectionEnabled(true);
    if (this->spectrumWidget_ != nullptr)
    {
        this->spectrumWidget_->setRangeSelectionEnabled(true);
        this->spectrumWidget_->resetFrequencyZoom();
    }
    this->autoFollowCheck_->setCheckedImmediately(false);
    this->autoFollowCheck_->setEnabled(false);
    this->waveformWidget_->setAutoFollow(false);
    {
        const QSignalBlocker blocker(this->freezeCheck_);
        this->freezeCheck_->setChecked(false);
    }
    this->waveformWidget_->setFrozen(false);

    const double duration_s = this->playbackSampleRateHz_ > 0.0
                                  ? static_cast<double>(this->playbackTotalSamples_) / this->playbackSampleRateHz_
                                  : 0.0;
    this->playbackPreviousWindowSeconds_ = this->windowSecondsSpin_->value();
    const double window_s = std::max(0.1, duration_s);
    {
        const QSignalBlocker blocker(this->windowSecondsSpin_);
        this->windowSecondsSpin_->setMaximum(std::max(120.0, window_s));
        this->windowSecondsSpin_->setValue(
            std::min(window_s, this->windowSecondsSpin_->maximum()));
    }
    this->waveformWidget_->setViewWindowSeconds(window_s);
    this->waveformWidget_->setViewRange(0, this->waveformWidget_->viewSpanSamples());
    this->updateWaveformApplyFeedback();
    this->waveformWidget_->setPlayheadSample(0, true);

    {
        const QSignalBlocker blocker(this->playbackSlider_);
        this->playbackSlider_->setRange(
            0, static_cast<int>(std::min<qint64>(this->playbackDurationMs(), std::numeric_limits<int>::max())));
        this->playbackSlider_->setValue(0);
    }
    this->playbackFileLabel_->setText(QFileInfo(this->playbackPath_).fileName());
    this->playbackFileLabel_->setToolTip(this->playbackPath_);
    SetPlaybackPlayPauseIcon(this->playbackToggleButton_, false);
    this->tabs_->setCurrentIndex(0);
    this->updatePlaybackUi();
    this->lastSpectrumUpdateMs_ = 0;
    this->applySpectrumSettings();
    this->applyStftSettings();
}

void beamedge::client::MainWindow::exitPlayback()
{
    if (!this->playbackActive_)
        return;
    this->pausePlayback();
    this->playbackActive_ = false;
    this->playbackRangeActive_ = false;
    this->playbackRangeStart_ = 0;
    this->playbackRangeEnd_ = 0;
    this->playbackSpectrumMaxHz_ = 0.0;
    {
        const QSignalBlocker resample_blocker(this->spectrumResampleButton_);
        const QSignalBlocker spin_blocker(this->spectrumResampleSpin_);
        this->spectrumResampleButton_->setChecked(false);
        this->spectrumResampleButton_->setText(I18N("开启重采样"));
        this->spectrumResampleSpin_->setEnabled(false);
        this->spectrumResampleApplyButton_->setEnabled(false);
        this->spectrumResampleRateHz_ = 0.0;
        SetButtonAccent(this->spectrumResampleButton_, false);
        SetButtonAccent(this->spectrumResampleMenuButton_, false);
        SetButtonIcon(this->spectrumResampleMenuButton_, QStringLiteral("resample"),
                      kIconIdle);
    }
    this->updateSpectrumResampleApplyState();
    this->updateSpectrumControls();
    if (this->playbackExportButton_ != nullptr)
        this->playbackExportButton_->setVisible(false);
    if (this->playbackCloseButton_ != nullptr)
        this->playbackCloseButton_->setVisible(false);
    this->waveformWidget_->setSelectionEnabled(false);
    if (this->spectrumWidget_ != nullptr)
    {
        this->spectrumWidget_->setRangeSelectionEnabled(false);
        this->spectrumWidget_->resetFrequencyZoom();
    }
    this->waveformWidget_->setPlayheadSample(0, false);
    this->waveformWidget_->setBuffer(&this->waveformBuffer_);
    this->autoFollowCheck_->setEnabled(true);
    this->autoFollowCheck_->setCheckedImmediately(true);
    this->waveformWidget_->setAutoFollow(true);
    {
        const QSignalBlocker blocker(this->freezeCheck_);
        this->freezeCheck_->setChecked(false);
    }
    this->waveformWidget_->setFrozen(false);
    {
        const QSignalBlocker blocker(this->windowSecondsSpin_);
        this->windowSecondsSpin_->setMaximum(120.0);
        const double restore = this->playbackPreviousWindowSeconds_ > 0.0
                                   ? this->playbackPreviousWindowSeconds_
                                   : this->config_.defaultWindowSeconds;
        this->windowSecondsSpin_->setValue(
            std::clamp(restore, 0.5, this->windowSecondsSpin_->maximum()));
    }
    this->playbackPreviousWindowSeconds_ = 0.0;
    this->waveformWidget_->setViewWindowSeconds(this->windowSecondsSpin_->value());
    this->updateWaveformApplyFeedback();
    this->waveformWidget_->resetView();
    this->playbackBar_->setVisible(false);
    if (this->playbackInfoBar_ != nullptr)
        this->playbackInfoBar_->setVisible(false);
    this->playbackFileLabel_->clear();
    if (this->playbackBeamformerLabel_ != nullptr)
        this->playbackBeamformerLabel_->clear();
    if (this->playbackSampleRateLabel_ != nullptr)
        this->playbackSampleRateLabel_->clear();
    if (this->playbackBandwidthLabel_ != nullptr)
        this->playbackBandwidthLabel_->clear();
    this->playbackBeamformerKey_.clear();
    this->playbackBeamformerChannel_.clear();
    this->playbackLowerFrequencyHz_ = 0.0;
    this->playbackUpperFrequencyHz_ = 0.0;
    this->playbackBandwidthValid_ = false;
    this->playbackSlider_->setRange(0, 0);
    this->playbackTotalSamples_ = 0;
    this->playbackSampleRateHz_ = 0.0;
    this->playheadSample_ = 0;
    this->playbackPath_.clear();
    this->playbackBuffer_ = WaveformBuffer();
    this->spectrumWidget_->clear();
    this->lastSpectrumUpdateMs_ = 0;
    this->applySpectrumSettings();
    this->applyStftSettings();
    this->logMessage(LOG("Exited .ebf playback"));
}

double beamedge::client::MainWindow::effectivePlaybackVolume() const
{
    if (this->playbackMuted_)
        return 0.0;
    return std::clamp(this->playbackVolumePercent_ / 100.0, 0.0, 1.0);
}

void beamedge::client::MainWindow::startPlaybackAudio()
{
    if (this->audioPlayer_ == nullptr)
        return;
    this->audioPlayer_->stop();
    if (!this->playbackActive_ || !this->playbackPlaying_ ||
        this->playbackSampleRateHz_ <= 0.0 || this->playbackTotalSamples_ <= 0)
        return;
    const double volume = this->effectivePlaybackVolume();
    if (volume <= 0.0)
        return;
    const qint64 end_sample = this->playbackRangeActive_ ? this->playbackRangeEnd_
                                                         : this->playbackTotalSamples_;
    if (end_sample <= this->playheadSample_)
        return;
    this->audioPlayer_->setVolume(volume);
    if (!this->audioPlayer_->start(&this->playbackBuffer_, this->playbackSampleRateHz_,
                                   this->playheadSample_, end_sample,
                                   this->playbackOpAmpGain_,
                                   this->playbackSensitivityDb_,
                                   this->playbackLowerFrequencyHz_,
                                   this->playbackUpperFrequencyHz_))
    {
        const QString error = this->audioPlayer_->errorString();
        this->logMessage(LOG("Audio playback failed: ") + I18n::englishText(error));
        this->statusBar()->showMessage(I18N("播放声音失败: %1").arg(error), 5000);
        return;
    }
    this->logMessage(LOG("Playing audio: fs=%1 Hz -> %2 Hz, op-amp gain=%3, sensitivity=%4 dB, 0 dBFS peak=%5 Pa")
                         .arg(this->playbackSampleRateHz_, 0, 'f', 0)
                         .arg(this->audioPlayer_->outputSampleRateHz(), 0, 'f', 0)
                         .arg(this->playbackOpAmpGain_, 0, 'g', 8)
                         .arg(this->playbackSensitivityDb_, 0, 'f', 2)
                         .arg(kAudioFullScalePressurePeakPa, 0, 'f', 2));
}

void beamedge::client::MainWindow::stopPlaybackAudio()
{
    if (this->audioPlayer_ != nullptr)
        this->audioPlayer_->stop();
}

void beamedge::client::MainWindow::onPlaybackToggle()
{
    if (!this->playbackActive_)
        return;
    if (this->playbackPlaying_)
    {
        this->pausePlayback();
        return;
    }
    if (this->playbackTotalSamples_ <= 0 || this->playbackSampleRateHz_ <= 0.0)
        return;
    if (this->playbackRangeActive_)
    {
        if (this->playbackRangeEnd_ <= this->playbackRangeStart_)
        {
            this->clearPlaybackRange();
        }
        else
        {
            if (this->playheadSample_ < this->playbackRangeStart_ ||
                this->playheadSample_ >= this->playbackRangeEnd_)
            {
                this->playheadSample_ = this->playbackRangeStart_;
            }
            this->waveformWidget_->setViewRange(
                this->playbackRangeStart_,
                this->playbackRangeEnd_ - this->playbackRangeStart_);
        }
    }
    if (!this->playbackRangeActive_ &&
        this->playheadSample_ >= this->playbackTotalSamples_)
    {
        this->playheadSample_ = 0;
    }
    this->playbackPlaying_ = true;
    this->playbackAnchorSample_ = this->playheadSample_;
    this->playbackAnchorMs_ = QDateTime::currentMSecsSinceEpoch();
    this->waveformWidget_->setPlayheadSample(this->playheadSample_, true);
    this->playbackTimer_->start();
    this->startPlaybackAudio();
    if (!this->playbackRangeActive_)
        this->updatePlaybackView();
    this->updatePlaybackUi();
}

void beamedge::client::MainWindow::pausePlayback()
{
    if (this->playbackTimer_ != nullptr)
        this->playbackTimer_->stop();
    this->stopPlaybackAudio();
    if (!this->playbackPlaying_)
        return;
    this->playbackPlaying_ = false;
    this->updatePlaybackUi();
}

void beamedge::client::MainWindow::onPlaybackClose()
{
    this->exitPlayback();
}

void beamedge::client::MainWindow::onPlaybackTimer()
{
    if (!this->playbackActive_ || !this->playbackPlaying_ ||
        this->playbackSampleRateHz_ <= 0.0)
        return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const double elapsed_s = static_cast<double>(now - this->playbackAnchorMs_) / 1000.0;
    const qint64 sample = this->playbackAnchorSample_ +
                          static_cast<qint64>(std::llround(elapsed_s * this->playbackSampleRateHz_));
    const qint64 limit = this->playbackRangeActive_ ? this->playbackRangeEnd_
                                                     : this->playbackTotalSamples_;

    if (sample >= limit)
    {
        this->playheadSample_ = limit;
        this->waveformWidget_->setPlayheadSample(this->playheadSample_, true);
        this->pausePlayback();
        if (!this->playbackRangeActive_)
            this->updatePlaybackView();
        this->updatePlaybackUi();
        return;
    }

    this->playheadSample_ = sample;
    this->waveformWidget_->setPlayheadSample(sample, true);
    this->updatePlaybackView();
    this->updatePlaybackUi();
}

void beamedge::client::MainWindow::onPlaybackSliderMoved(int ms)
{
    if (!this->playbackActive_ || this->playbackSampleRateHz_ <= 0.0)
        return;
    this->seekPlayback(static_cast<qint64>(
        std::llround(static_cast<double>(ms) / 1000.0 * this->playbackSampleRateHz_)));
}

void beamedge::client::MainWindow::seekPlayback(qint64 sample)
{
    if (!this->playbackActive_)
        return;
    this->playheadSample_ = std::max<qint64>(
        0, std::min<qint64>(sample, this->playbackTotalSamples_));
    if (this->playbackRangeActive_ &&
        (this->playheadSample_ < this->playbackRangeStart_ ||
         this->playheadSample_ > this->playbackRangeEnd_))
    {
        this->clearPlaybackRange();
    }
    if (this->playbackPlaying_)
    {
        this->playbackAnchorSample_ = this->playheadSample_;
        this->playbackAnchorMs_ = QDateTime::currentMSecsSinceEpoch();
        this->startPlaybackAudio();
    }
    this->waveformWidget_->setPlayheadSample(this->playheadSample_, true);
    this->updatePlaybackView();
    this->updatePlaybackUi();
}

void beamedge::client::MainWindow::onWaveformRangeSelected(qint64 startSample, qint64 endSample)
{
    if (!this->playbackActive_)
        return;
    this->selectPlaybackRange(startSample, endSample);
}

void beamedge::client::MainWindow::onSelectPlaybackRange()
{
    if (!this->playbackActive_ || this->playbackSampleRateHz_ <= 0.0 ||
        this->playbackTotalSamples_ <= 0)
        return;

    this->pausePlayback();
    const double duration_s = static_cast<double>(this->playbackTotalSamples_) /
                              this->playbackSampleRateHz_;
    double start_s = static_cast<double>(this->waveformWidget_->viewStartSamples()) /
                     this->playbackSampleRateHz_;
    double end_s = start_s + static_cast<double>(this->waveformWidget_->viewSpanSamples()) /
                                 this->playbackSampleRateHz_;
    start_s = std::max(0.0, std::min(start_s, duration_s));
    end_s = std::max(0.0, std::min(end_s, duration_s));
    if (end_s <= start_s)
    {
        start_s = 0.0;
        end_s = duration_s;
    }

    TimeRangeDialog dialog(duration_s, start_s, end_s, this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const qint64 start = static_cast<qint64>(std::llround(
        dialog.startSeconds() * this->playbackSampleRateHz_));
    const qint64 end = static_cast<qint64>(std::llround(
        dialog.endSeconds() * this->playbackSampleRateHz_));
    this->selectPlaybackRange(start, end);
}

void beamedge::client::MainWindow::selectPlaybackRange(qint64 startSample, qint64 endSample)
{
    if (!this->playbackActive_ || this->playbackSampleRateHz_ <= 0.0 ||
        this->playbackTotalSamples_ <= 0)
        return;

    startSample = std::max<qint64>(0, std::min<qint64>(startSample, this->playbackTotalSamples_));
    endSample = std::max<qint64>(0, std::min<qint64>(endSample, this->playbackTotalSamples_));
    if (endSample <= startSample)
        return;
    if (endSample - startSample < 16)
    {
        this->statusBar()->showMessage(I18N("选择的时间段过短"), 3000);
        return;
    }

    this->pausePlayback();
    this->playbackRangeActive_ = true;
    this->playbackRangeStart_ = startSample;
    this->playbackRangeEnd_ = endSample;
    this->playheadSample_ = startSample;
    this->waveformWidget_->setViewRange(startSample, endSample - startSample);
    this->waveformWidget_->setPlayheadSample(startSample, true);
    this->updatePlaybackUi();

    const double fs = this->playbackSampleRateHz_;
    this->logMessage(LOG("Playback range: %1 - %2 s (%3 - %4 samples)")
                         .arg(static_cast<double>(startSample) / fs, 0, 'f', 3)
                         .arg(static_cast<double>(endSample) / fs, 0, 'f', 3)
                         .arg(startSample)
                         .arg(endSample));
    this->statusBar()->showMessage(
        I18N("已选择回放时间段 %1 - %2 s")
            .arg(static_cast<double>(startSample) / fs, 0, 'f', 3)
            .arg(static_cast<double>(endSample) / fs, 0, 'f', 3),
        5000);
}

void beamedge::client::MainWindow::clearPlaybackRange()
{
    this->playbackRangeActive_ = false;
    this->playbackRangeStart_ = 0;
    this->playbackRangeEnd_ = 0;
}

void beamedge::client::MainWindow::updatePlaybackInfoBar()
{
    if (this->playbackBeamformerLabel_ != nullptr)
    {
        this->playbackBeamformerLabel_->setText(
            I18N("波束形成器: %1")
                .arg(BeamformerDisplayText(this->playbackBeamformerKey_,
                                           this->playbackBeamformerChannel_)));
    }
    if (this->playbackSampleRateLabel_ != nullptr)
    {
        this->playbackSampleRateLabel_->setText(
            this->playbackSampleRateHz_ > 0.0
                ? I18N("采样率: %1 Hz").arg(FormatFrequencyValue(this->playbackSampleRateHz_))
                : I18N("采样率: -"));
    }
    if (this->playbackBandwidthLabel_ != nullptr)
    {
        if (this->playbackBandwidthValid_)
        {
            this->playbackBandwidthLabel_->setText(
                I18N("带宽: %1–%2 Hz")
                    .arg(FormatFrequencyValue(this->playbackLowerFrequencyHz_),
                         FormatFrequencyValue(this->playbackUpperFrequencyHz_)));
            this->playbackBandwidthLabel_->setToolTip(
                I18N("通带: %1–%2 Hz, 带宽: %3 Hz")
                    .arg(FormatFrequencyValue(this->playbackLowerFrequencyHz_),
                         FormatFrequencyValue(this->playbackUpperFrequencyHz_),
                         FormatFrequencyValue(this->playbackUpperFrequencyHz_ -
                                              this->playbackLowerFrequencyHz_)));
        }
        else
        {
            this->playbackBandwidthLabel_->setText(I18N("带宽: -"));
            this->playbackBandwidthLabel_->setToolTip(
                I18N("录制文件未包含通带频率信息."));
        }
    }
}

void beamedge::client::MainWindow::updateScanPlaybackInfoBar()
{
    if (this->scanPlaybackBeamformerLabel_ != nullptr)
    {
        this->scanPlaybackBeamformerLabel_->setText(
            I18N("波束形成器: %1")
                .arg(BeamformerDisplayText(this->scanPlaybackBeamformerKey_,
                                           this->scanPlaybackBeamformerChannel_)));
    }
    if (this->scanPlaybackSampleRateLabel_ != nullptr)
    {
        this->scanPlaybackSampleRateLabel_->setText(
            this->scanPlaybackSampleRateHz_ > 0.0
                ? I18N("采样率: %1 Hz").arg(FormatFrequencyValue(this->scanPlaybackSampleRateHz_))
                : I18N("采样率: -"));
    }
    if (this->scanPlaybackBandwidthLabel_ != nullptr)
    {
        if (this->scanPlaybackBandwidthValid_)
        {
            this->scanPlaybackBandwidthLabel_->setText(
                I18N("带宽: %1–%2 Hz")
                    .arg(FormatFrequencyValue(this->scanPlaybackLowerFrequencyHz_),
                         FormatFrequencyValue(this->scanPlaybackUpperFrequencyHz_)));
            this->scanPlaybackBandwidthLabel_->setToolTip(
                I18N("通带: %1–%2 Hz, 带宽: %3 Hz")
                    .arg(FormatFrequencyValue(this->scanPlaybackLowerFrequencyHz_),
                         FormatFrequencyValue(this->scanPlaybackUpperFrequencyHz_),
                         FormatFrequencyValue(this->scanPlaybackUpperFrequencyHz_ -
                                              this->scanPlaybackLowerFrequencyHz_)));
        }
        else
        {
            this->scanPlaybackBandwidthLabel_->setText(I18N("带宽: -"));
            this->scanPlaybackBandwidthLabel_->setToolTip(
                I18N("录制文件未包含通带频率信息."));
        }
    }
}

void beamedge::client::MainWindow::updatePlaybackUi()
{
    if (!this->playbackActive_)
        return;
    this->updatePlaybackInfoBar();
    const qint64 duration_ms = this->playbackDurationMs();
    const qint64 position_ms = this->playbackSampleRateHz_ > 0.0
                                   ? static_cast<qint64>(std::llround(
                                         static_cast<double>(this->playheadSample_) * 1000.0 /
                                         this->playbackSampleRateHz_))
                                   : 0;
    if (!this->playbackSlider_->isSliderDown())
    {
        const QSignalBlocker blocker(this->playbackSlider_);
        this->playbackSlider_->setValue(static_cast<int>(
            std::min<qint64>(position_ms, this->playbackSlider_->maximum())));
    }
    this->playbackTimeLabel_->setText(this->formatPlaybackTime(position_ms) +
                                      QStringLiteral(" / ") +
                                      this->formatPlaybackTime(duration_ms));
    SetPlaybackPlayPauseIcon(this->playbackToggleButton_, this->playbackPlaying_);
}

void beamedge::client::MainWindow::updatePlaybackView()
{
    if (!this->playbackActive_ || this->playbackTotalSamples_ <= 0)
        return;
    if (this->playbackRangeActive_ || this->freezeCheck_->isChecked())
        return;

    const qint64 span = this->waveformWidget_->viewSpanSamples();
    qint64 start = this->playheadSample_ - span / 2;
    const qint64 max_start = std::max<qint64>(0, this->playbackTotalSamples_ - span);
    start = std::max<qint64>(0, std::min<qint64>(start, max_start));
    this->waveformWidget_->setViewRange(start, span);
}

qint64 beamedge::client::MainWindow::playbackDurationMs() const
{
    if (this->playbackSampleRateHz_ <= 0.0)
        return 0;
    return static_cast<qint64>(std::llround(
        static_cast<double>(this->playbackTotalSamples_) * 1000.0 / this->playbackSampleRateHz_));
}

QString beamedge::client::MainWindow::formatPlaybackTime(qint64 ms) const
{
    ms = std::max<qint64>(0, ms);
    const qint64 total_seconds = ms / 1000;
    const qint64 hours = total_seconds / 3600;
    const qint64 minutes = (total_seconds / 60) % 60;
    const qint64 seconds = total_seconds % 60;
    const qint64 millis = ms % 1000;
    if (hours > 0)
    {
        return QStringLiteral("%1:%2:%3.%4")
            .arg(hours)
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(seconds, 2, 10, QLatin1Char('0'))
            .arg(millis, 3, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2.%3")
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(seconds, 2, 10, QLatin1Char('0'))
        .arg(millis, 3, 10, QLatin1Char('0'));
}

void beamedge::client::MainWindow::onExportPlaybackCsv()
{
    if (!this->playbackActive_ || this->playbackPath_.isEmpty())
    {
        this->logMessage(LOG("No playback file is open"));
        return;
    }

    const QString ebf_path = this->playbackPath_;
    const QFileInfo ebf_info(ebf_path);
    const QString suggested = ebf_info.absolutePath() + QLatin1Char('/') +
                              ebf_info.completeBaseName() + QStringLiteral(".csv");
    const QString csv_path = QFileDialog::getSaveFileName(
        this, I18N("导出 CSV"), suggested,
        I18N("CSV 文件 (*.csv);;所有文件 (*)"));
    if (csv_path.isEmpty())
        return;
    if (QFileInfo(csv_path).absoluteFilePath() == ebf_info.absoluteFilePath())
    {
        QMessageBox::warning(this, I18N("导出 CSV"),
                             I18N("CSV 输出路径不能与 .ebf 相同"));
        return;
    }

    QProgressDialog progress(I18N("正在导出 CSV..."), I18N("取消"), 0, 1000, this);
    progress.setWindowTitle(I18N("导出 CSV"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.setValue(0);

    QString error;
    EbfCsvExportResult result;
    const bool ok = exportEbfToCsv(
        ebf_path, csv_path, &error,
        [&progress](qint64 processed, qint64 total)
        {
            if (total > 0)
                progress.setValue(static_cast<int>(
                    std::min<qint64>(1000, processed * 1000 / total)));
            QCoreApplication::processEvents();
            return !progress.wasCanceled();
        },
        &result);
    const bool canceled = progress.wasCanceled();
    progress.setValue(1000);

    if (!ok)
    {
        if (canceled)
        {
            this->logMessage(LOG("CSV export cancelled"));
        }
        else
        {
            this->logMessage(LOG("CSV export failed: ") + error);
            QMessageBox::warning(this, I18N("导出 CSV"), error);
        }
        return;
    }

    this->logMessage(LOG("CSV export complete: %1 | frames=%2 rows=%3")
                         .arg(csv_path)
                         .arg(result.frames)
                         .arg(result.rows));
    if (result.truncated)
        this->logMessage(LOG("Source .ebf ends unexpectedly; exported the complete frames"));
    if (!result.hasFooter)
        this->logMessage(LOG("Source .ebf has no footer; the recording may not have stopped cleanly"));
    this->statusBar()->showMessage(
        I18N("CSV 导出完成: %1(%2 行)").arg(QFileInfo(csv_path).fileName()).arg(result.rows),
        5000);
}

void beamedge::client::MainWindow::onExportSpectrumCsv()
{
    SpectrumWidget::ExportData data;
    if (this->spectrumWidget_ == nullptr || !this->spectrumWidget_->spectrumExportData(&data))
    {
        this->statusBar()->showMessage(I18N("当前没有可导出的频谱数据"), 3000);
        return;
    }

    QString suggested = QStringLiteral("spectrum.csv");
    if (this->playbackActive_ && !this->playbackPath_.isEmpty())
    {
        const QFileInfo info(this->playbackPath_);
        suggested = info.absolutePath() + QLatin1Char('/') +
                    info.completeBaseName() + QStringLiteral("_spectrum.csv");
    }
    const QString path = QFileDialog::getSaveFileName(
        this, I18N("导出频谱 CSV"), suggested,
        I18N("CSV 文件 (*.csv);;所有文件 (*)"));
    if (path.isEmpty())
        return;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        QMessageBox::warning(this, I18N("导出频谱 CSV"),
                             I18N("无法写入 CSV 文件: %1").arg(file.errorString()));
        return;
    }
    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    out << "# Sample rate: " << QString::number(data.sampleRateHz, 'f', 3) << " Hz\n";
    out << "# Samples: " << data.sourceSamples << "\n";
    out << "# FFT size: " << data.fftSize << "\n";
    out << "# Bins: " << data.frequencies.size() << "\n";
    if (this->spectrumWindowCombo_ != nullptr)
    {
        out << "# Window: "
            << SpectrumWindowName(static_cast<SpectrumWindow>(
                   this->spectrumWindowCombo_->currentData().toInt()))
            << "\n";
    }
    out << "# Remove DC: yes\n";
    out << "# Resample rate: "
        << (this->spectrumResampleRateHz_ > 0.0
                ? QString::number(this->spectrumResampleRateHz_, 'f', 3) + QStringLiteral(" Hz")
                : QStringLiteral("none"))
        << "\n";
    out << "# Spectrum scale: "
        << (this->spectrumScaleCombo_ != nullptr &&
                    this->spectrumScaleCombo_->currentData().toInt() != 0
                ? "power dB"
                : "linear amplitude")
        << "\n";
    out << "Frequency (Hz),Amplitude,Power (dB)\n";
    const int count = std::min(data.frequencies.size(), data.magnitudes.size());
    for (int i = 0; i < count; ++i)
    {
        const double amplitude = data.magnitudes[i];
        const double power_db = 20.0 * std::log10(std::max(1e-12, amplitude));
        out << QString::number(data.frequencies[i], 'g', 12) << ','
            << QString::number(amplitude, 'e', 8) << ','
            << QString::number(power_db, 'f', 6) << '\n';
    }
    file.close();
    this->statusBar()->showMessage(
        I18N("已导出频谱 CSV: %1").arg(QFileInfo(path).fileName()), 4000);
    this->logMessage(LOG("Spectrum CSV exported: ") + path);
}

void beamedge::client::MainWindow::onExportStftPng()
{
    if (this->stftWidget_ == nullptr || !this->stftWidget_->hasData())
    {
        this->statusBar()->showMessage(I18N("当前没有可导出的时频图"), 3000);
        return;
    }

    QString suggested = QStringLiteral("stft.png");
    if (this->playbackActive_ && !this->playbackPath_.isEmpty())
    {
        const QFileInfo info(this->playbackPath_);
        suggested = info.absolutePath() + QLatin1Char('/') +
                    info.completeBaseName() + QStringLiteral("_stft.png");
    }
    const QString path = QFileDialog::getSaveFileName(
        this, I18N("导出 STFT 图片"), suggested,
        I18N("PNG 图片 (*.png);;所有文件 (*)"));
    if (path.isEmpty())
        return;

    const QImage image = this->stftWidget_->renderImage(QSize(960, 540), 2.0);
    if (image.isNull() || !image.save(path, "PNG"))
    {
        QMessageBox::warning(this, I18N("导出 STFT 图片"),
                             I18N("无法写入 PNG 文件"));
        return;
    }
    this->statusBar()->showMessage(
        I18N("已导出 STFT 图片: %1").arg(QFileInfo(path).fileName()), 4000);
    this->logMessage(LOG("STFT image exported: ") + path);
}

void beamedge::client::MainWindow::onExportStftCsv()
{
    SpectrumWidget::StftExportData data;
    if (this->stftWidget_ == nullptr || !this->stftWidget_->stftExportData(&data))
    {
        this->statusBar()->showMessage(I18N("当前没有可导出的时频数据"), 3000);
        return;
    }

    QString suggested = QStringLiteral("stft.csv");
    if (this->playbackActive_ && !this->playbackPath_.isEmpty())
    {
        const QFileInfo info(this->playbackPath_);
        suggested = info.absolutePath() + QLatin1Char('/') +
                    info.completeBaseName() + QStringLiteral("_stft.csv");
    }
    const QString path = QFileDialog::getSaveFileName(
        this, I18N("导出 STFT CSV"), suggested,
        I18N("CSV 文件 (*.csv);;所有文件 (*)"));
    if (path.isEmpty())
        return;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        QMessageBox::warning(this, I18N("导出 STFT CSV"),
                             I18N("无法写入 CSV 文件: %1").arg(file.errorString()));
        return;
    }
    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    out << "# Sample rate: " << QString::number(data.sampleRateHz, 'f', 3) << " Hz\n";
    out << "# FFT size: " << data.fftSize << "\n";
    out << "# Frames: " << data.frames << "\n";
    out << "# Bins: " << data.bins << "\n";
    if (this->stftWindowCombo_ != nullptr)
    {
        out << "# Window: "
            << SpectrumWindowName(static_cast<SpectrumWindow>(
                   this->stftWindowCombo_->currentData().toInt()))
            << "\n";
    }
    out << "# Overlap: "
        << (data.overlap >= 0.0
                ? QString::number(data.overlap * 100.0, 'f', 0) + QStringLiteral("%")
                : QStringLiteral("auto (interval)"))
        << "\n";
    out << "Time (s),Frequency (Hz),Amplitude,Power (dB)\n";

    QProgressDialog progress(I18N("正在导出 STFT CSV..."), I18N("取消"),
                             0, std::max(1, data.frames), this);
    progress.setWindowTitle(I18N("导出 STFT CSV"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(300);
    bool canceled = false;
    for (int frame = 0; frame < data.frames && !canceled; ++frame)
    {
        if ((frame & 31) == 0)
        {
            progress.setValue(frame);
            QCoreApplication::processEvents();
            if (progress.wasCanceled())
            {
                canceled = true;
                break;
            }
        }
        const double time = data.times.value(frame, 0.0);
        for (int bin = 0; bin < data.bins; ++bin)
        {
            const double frequency = data.frequencies.value(bin, 0.0);
            const double amplitude = data.magnitudes.value(frame * data.bins + bin, 0.0f);
            const double power_db = 20.0 * std::log10(std::max(1e-12, amplitude));
            out << QString::number(time, 'f', 6) << ','
                << QString::number(frequency, 'g', 12) << ','
                << QString::number(amplitude, 'e', 8) << ','
                << QString::number(power_db, 'f', 6) << '\n';
        }
    }
    progress.setValue(data.frames);
    file.close();
    if (canceled)
    {
        QFile::remove(path);
        this->statusBar()->showMessage(I18N("已取消 STFT CSV 导出"), 4000);
        this->logMessage(LOG("STFT CSV export canceled"));
        return;
    }
    this->statusBar()->showMessage(
        I18N("已导出 STFT CSV: %1").arg(QFileInfo(path).fileName()), 5000);
    this->logMessage(LOG("STFT CSV exported: ") + path);
}

void beamedge::client::MainWindow::onOpenSettings()
{
    this->showSettings(0);
}

void beamedge::client::MainWindow::showSettings(int tab_index)
{
    AppConfig initial = this->config_;
    initial.recordingDirectory = this->recordingDirectoryPath();
    AlgorithmValues dialog_algorithm = this->algorithmValues_;
    dialog_algorithm.samplingFrequency = this->fsSpin_->value();
    SettingsDialog dialog(initial, dialog_algorithm, this->serverLimits_, this);
    dialog.setCalibrationValues(this->sensitivityAt1kHzDb_, this->sensitivityValid_,
                                this->opAmpGain_, this->opAmpGainValid_);
    dialog.setHardwareSamplingFrequency(this->hardwareSamplingFrequency_,
                                        this->hardwareConfiguredFrequency_);
    dialog.setScanSettings(this->config_.scanPointsHalf,
                           this->config_.scanAltMinDeg,
                           this->config_.scanAlgorithm,
                           this->config_.scanTaper,
                           this->config_.scanWeighting);
    dialog.setPowerStatus(this->powerMode_, this->powerStatusValid_);
    dialog.setServerReady(this->serverReady());
    dialog.setCurrentTab(tab_index);
    this->settingsDialog_ = &dialog;
    connect(&dialog, &SettingsDialog::readAlgorithmRequested, this, [this, &dialog]()
            {
                if (!this->serverReady())
                {
                    dialog.setAlgorithmStatus(I18N("服务器身份未确认, 无法读取算法参数."));
                    return;
                }
                dialog.setAlgorithmStatus(I18N("已请求读取服务端算法参数..."));
                this->sendCommand(QStringLiteral("read_algorithm_parameters"));
            });
    connect(&dialog, &SettingsDialog::checkAlgorithmRequested, this, [this, &dialog]()
            {
                if (!this->serverReady())
                {
                    dialog.setAlgorithmStatus(I18N("服务器身份未确认, 无法检查算法参数."));
                    return;
                }
                const AlgorithmValues values = dialog.currentAlgorithmValues();
                QString error;
                if (!this->validateAlgorithmValues(values, &error))
                {
                    dialog.setAlgorithmStatus(I18N("参数检查失败: ") + error);
                    return;
                }
                dialog.setAlgorithmStatus(I18N("已请求服务端检查算法参数..."));
                this->sendCommand(QStringLiteral("validate_config"), this->algorithmParameters(values));
            });
    connect(&dialog, &SettingsDialog::applyRequested, this, [this, &dialog]()
            { this->applySettingsFromDialog(dialog); });
    connect(&dialog, &SettingsDialog::mutualExclusionChanged, this, [this](bool enabled)
            {
                AppConfig updated = this->config_;
                updated.mutualExclusion = enabled;
                QString error;
                if (!saveAppConfig(updated, &error))
                {
                    this->logMessage(QStringLiteral("Failed to save settings: ") + error);
                    this->statusBar()->showMessage(I18N("保存设置失败: ") + error, 5000);
                    return;
                }
                this->applyConfig(updated);
                this->logMessage(QStringLiteral("Mutual exclusion control: %1")
                                     .arg(enabled ? QStringLiteral("enabled")
                                                  : QStringLiteral("disabled")));
            });
    connect(&dialog, &SettingsDialog::mockConnectRequested, this, [this, &dialog]()
            {
                dialog.reject();
                this->onMockClicked();
            });
    connect(&dialog, &SettingsDialog::powerModeRequested, this, [this](const QString &mode)
            {
                QJsonObject params;
                params["mode"] = mode;
                this->logMessage(QStringLiteral("Set power mode: %1").arg(mode));
                this->sendCommand(QStringLiteral("set_power_mode"), params);
            });
    connect(&dialog, &SettingsDialog::standbyStatusRefreshRequested, this, [this]()
            {
                if (this->standbyClient_ == nullptr || this->standbyClient_->isActive())
                    return;
                const QString host = this->currentHost_.isEmpty() ? this->config_.host
                                                                  : this->currentHost_;
                this->standbyClient_->request(host, this->config_.updatePort,
                                              QStringLiteral("get_standby_status"),
                                              QJsonObject(), 5000);
            });
    connect(&dialog, &SettingsDialog::standbyActionRequested, this, [this](const QString &cmd)
            {
                if (this->standbyClient_ == nullptr || this->standbyClient_->isActive())
                    return;
                const QString host = this->currentHost_.isEmpty() ? this->config_.host
                                                                  : this->currentHost_;
                QJsonObject params;
                params["token"] = this->config_.updateToken.trimmed();
                this->logMessage(QStringLiteral("FPGA standby request: %1").arg(cmd));
                this->standbyClient_->request(host, this->config_.updatePort, cmd,
                                              params, 5000);
            });
    if (this->serverReady())
        this->sendCommand(QStringLiteral("get_status"));
    dialog.exec();
    const AppConfig dialog_config = dialog.config();
    if (dialog_config.language != this->config_.language ||
        dialog_config.theme != this->config_.theme ||
        dialog_config.checkUpdatesOnStartup != this->config_.checkUpdatesOnStartup ||
        dialog_config.mutualExclusion != this->config_.mutualExclusion)
    {
        AppConfig updated = this->config_;
        updated.language = dialog_config.language;
        updated.theme = dialog_config.theme;
        updated.checkUpdatesOnStartup = dialog_config.checkUpdatesOnStartup;
        updated.mutualExclusion = dialog_config.mutualExclusion;
        updated.hasUiSettings = true;
        QString error;
        if (!saveAppConfig(updated, &error))
            this->logMessage(QStringLiteral("Failed to save UI settings: ") + error);
        else
        {
            this->applyConfig(updated);
            this->logMessage(QStringLiteral("UI settings saved: ") + appConfigFilePath());
        }
    }
    this->settingsDialog_ = nullptr;
}

void beamedge::client::MainWindow::applySettingsFromDialog(SettingsDialog &dialog)
{
    if (!dialog.applyChanges())
    {
        dialog.setApplyFailure(I18N("设置未应用, 请检查输入."));
        return;
    }

    const AppConfig previous = this->config_;
    AppConfig updated = dialog.config();
    const AlgorithmValues updated_algorithm = dialog.algorithmValues();
    const AlgorithmValues current_algorithm = this->algorithmValues_;
    const bool algorithm_changed =
        !SameValue(updated_algorithm.samplingFrequency, current_algorithm.samplingFrequency) ||
        !SameValue(updated_algorithm.waveVelocity, current_algorithm.waveVelocity) ||
        !SameValue(updated_algorithm.lowerFrequency, current_algorithm.lowerFrequency) ||
        !SameValue(updated_algorithm.upperFrequency, current_algorithm.upperFrequency) ||
        !SameValue(updated_algorithm.snapshotWindow, current_algorithm.snapshotWindow) ||
        !SameValue(updated_algorithm.covarianceAverage, current_algorithm.covarianceAverage);
    if (algorithm_changed && (this->recordingUi_ || this->scanRecordingUi_))
    {
        this->logMessage(LOG("Cannot change the sample rate or algorithm parameters while recording"));
        this->statusBar()->showMessage(
            I18N("录制中不可修改采样率或算法参数, 请先停止录制."), 5000);
        dialog.setApplyFailure(I18N("录制中不可修改采样率或算法参数, 请先停止录制."));
        return;
    }
    if (algorithm_changed)
    {
        QString validation_error;
        QString english_validation_error;
        if (!this->validateAlgorithmValues(updated_algorithm, &validation_error,
                                           &english_validation_error))
        {
            this->logMessage(LOG("Algorithm parameters not applied: ") +
                             english_validation_error);
            dialog.setApplyFailure(I18N("算法参数无效: ") + validation_error);
            return;
        }
        updated.algorithmSamplingFrequency = updated_algorithm.samplingFrequency;
        updated.algorithmWaveVelocity = updated_algorithm.waveVelocity;
        updated.algorithmLowerFrequency = updated_algorithm.lowerFrequency;
        updated.algorithmUpperFrequency = updated_algorithm.upperFrequency;
        updated.algorithmSnapshotWindow = updated_algorithm.snapshotWindow;
        updated.algorithmCovarianceAverage = updated_algorithm.covarianceAverage;
        updated.hasAlgorithmSettings = true;
    }
    QString error;
    if (!saveAppConfig(updated, &error))
    {
        this->logMessage(LOG("Failed to save settings: ") + error);
        dialog.setApplyFailure(I18N("保存设置失败: ") + error);
        return;
    }
    this->applyConfig(updated);
    this->logMessage(LOG("Settings saved: ") + appConfigFilePath());

    this->settingsApplyActive_ = true;
    this->settingsApplyFailed_ = false;
    this->settingsApplyError_.clear();
    this->settingsPendingAlgorithmAcks_ = 0;
    this->settingsPendingScanAcks_ = 0;

    if (algorithm_changed)
    {
        this->applyAlgorithmValuesToUi(updated_algorithm, false);
        if (this->serverReady())
        {
            this->pendingAlgorithmValues_ = updated_algorithm;
            this->applyParametersPending_ = true;
            this->algorithmSyncAttempted_ = true;
            this->updateApplyFeedback();
            this->sendCommand(QStringLiteral("change_algorithm_parameters"),
                              this->algorithmParameters(updated_algorithm));
            this->settingsPendingAlgorithmAcks_ = 1;
            this->logMessage(LOG("Algorithm parameters sent; waiting for the server to restart the beamformer"));
        }
        else
        {
            this->logMessage(LOG("Server identity not confirmed; algorithm parameters saved to the local configuration"));
        }
    }

    const bool scan_enable_changed =
        previous.scanPointsHalf != updated.scanPointsHalf ||
        previous.scanAltMinDeg != updated.scanAltMinDeg ||
        previous.scanAlgorithm != updated.scanAlgorithm ||
        previous.scanWeighting != updated.scanWeighting;
    const bool scan_taper_changed = previous.scanTaper != updated.scanTaper;
    if (scan_enable_changed || scan_taper_changed)
    {
        if (this->serverReady())
        {
            bool taper_sent = false;
            if (scan_taper_changed)
            {
                this->sendChangeScanTaperCommand(QStringLiteral("settings changed"));
                ++this->settingsPendingScanAcks_;
                taper_sent = true;
            }
            if (scan_enable_changed && this->scanEnabled_)
            {
                if (!taper_sent)
                {
                    this->sendChangeScanTaperCommand(QStringLiteral("scan settings changed, auto restart"));
                    ++this->settingsPendingScanAcks_;
                }
                this->sendEnableScanCommand(QStringLiteral("scan settings changed, auto restart"));
                ++this->settingsPendingScanAcks_;
            }
            else if (scan_enable_changed)
            {
                this->logMessage(LOG("Scan settings saved; take effect the next time scan is enabled"));
            }
        }
        else
        {
            this->logMessage(LOG("Scan settings saved; take effect the next time scan is enabled"));
        }
    }

    this->updateApplyFeedback();
    if (this->settingsPendingAlgorithmAcks_ > 0 || this->settingsPendingScanAcks_ > 0)
        dialog.setApplyPending();
    else
        this->finishSettingsApply();
}

void beamedge::client::MainWindow::finishSettingsApply()
{
    if (!this->settingsApplyActive_)
        return;
    if (this->settingsPendingAlgorithmAcks_ > 0 || this->settingsPendingScanAcks_ > 0)
        return;
    this->settingsApplyActive_ = false;
    if (this->settingsApplyFailed_)
    {
        const QString error = this->settingsApplyError_.isEmpty()
                                  ? I18N("未知错误")
                                  : this->settingsApplyError_;
        if (this->settingsDialog_ != nullptr)
            this->settingsDialog_->setApplyFailure(error);
        this->logMessage(LOG("Failed to apply settings: ") + I18n::englishText(error));
        this->statusBar()->showMessage(I18N("设置应用失败: ") + error, 8000);
    }
    else
    {
        if (this->settingsDialog_ != nullptr)
            this->settingsDialog_->setApplySuccess();
        this->logMessage(LOG("Settings applied"));
        this->statusBar()->showMessage(I18N("设置已应用"), 5000);
    }
}

void beamedge::client::MainWindow::noteSettingsApplyFailure(const QString &detail)
{
    if (!this->settingsApplyActive_)
        return;
    this->settingsApplyFailed_ = true;
    if (this->settingsApplyError_.isEmpty())
        this->settingsApplyError_ = detail;
    this->settingsPendingAlgorithmAcks_ = 0;
    this->settingsPendingScanAcks_ = 0;
    this->finishSettingsApply();
}

void beamedge::client::MainWindow::applyConfig(const AppConfig &config)
{
    const AppConfig previous = this->config_;
    this->config_ = config;
    this->syncDeviceManagementTarget();

    this->updateConnectionButtons();

    this->waveformWidget_->setDefaultWindowSeconds(this->config_.defaultWindowSeconds);
    if (this->hemisphereWidget_ != nullptr)
        this->hemisphereWidget_->setResolution(this->config_.heatmapResolution);
    {
        const QSignalBlocker blocker(this->windowSecondsSpin_);
        this->windowSecondsSpin_->setValue(this->config_.defaultWindowSeconds);
    }
    this->waveformBuffer_.configure(this->currentSampleRateHz(), this->config_.historySeconds);
    if (!this->playbackActive_)
    {
        this->waveformWidget_->setViewWindowSeconds(this->config_.defaultWindowSeconds);
        this->waveformWidget_->resetView();
    }

    if (previous.beamQueueFrames != this->config_.beamQueueFrames ||
        previous.commandTimeoutMs != this->config_.commandTimeoutMs)
    {
        this->logMessage(LOG("Receive queue frames / command timeout take effect after restart"));
    }
    if (!this->config_.autoReconnect && this->reconnectTimer_ != nullptr)
    {
        this->reconnectTimer_->stop();
        if (!this->connected_ && !this->connecting_)
        {
            this->updateConnectionStatus(I18N("未连接"));
            this->updateConnectSpinnerState();
        }
    }
    if (previous.mutualExclusion != this->config_.mutualExclusion)
    {
        if (this->mutualExclusionTimer_ != nullptr)
            this->mutualExclusionTimer_->stop();
        this->mutualExclusionStableTab_ =
            this->tabs_ != nullptr ? this->tabs_->currentIndex() : -1;
        if (this->config_.mutualExclusion && this->serverReady())
            this->syncMutualExclusionMemory();
    }
    this->updateRecordingUi();
    this->updateWaveformApplyFeedback();
}

void beamedge::client::MainWindow::onScanModeChanged(int index)
{
    this->hemisphereWidget_->setDisplayMode(
        index == 1 ? HemisphereWidget::DisplayMode::SoundPressure
                   : HemisphereWidget::DisplayMode::Spl);
}

void beamedge::client::MainWindow::onOpenScanPlayback()
{
    QString start_dir = this->recordingDirectoryPath();
    if (start_dir.isEmpty() || !QDir(start_dir).exists())
        start_dir = QDir::homePath();

    const QString path = QFileDialog::getOpenFileName(
        this, I18N("打开扫描回放"), start_dir,
        I18N("BeamEdge 扫描录制 (*.escn *.part);;所有文件 (*)"));
    if (!path.isEmpty())
        this->loadScanPlaybackFile(path);
}

bool beamedge::client::MainWindow::loadScanPlaybackFile(const QString &path)
{
    ScanReader reader;
    QString error;
    if (!reader.open(path, &error))
    {
        this->logMessage(LOG("Scan playback failed: ") + error);
        QMessageBox::warning(this, I18N("扫描回放"), error);
        return false;
    }

    QVector<ScanFrame> frames;
    QVector<qint64> raw_times;
    ScanFrame frame;
    ScanReader::Result result = ScanReader::Result::End;
    while ((result = reader.next(&frame, &error)) == ScanReader::Result::Frame)
    {
        frames.push_back(frame);
        raw_times.push_back(frame.arrivalMs > 0
                                ? frame.arrivalMs
                                : static_cast<qint64>(frame.timestampNs / 1000000ULL));
    }
    if (result == ScanReader::Result::Error)
    {
        this->logMessage(LOG("Scan playback failed: ") + error);
        QMessageBox::warning(this, I18N("扫描回放"), error);
        return false;
    }
    if (frames.isEmpty())
    {
        const QString message = I18N("扫描录制中没有数据");
        this->logMessage(LOG("Scan playback failed: ") + I18n::englishText(message));
        QMessageBox::warning(this, I18N("扫描回放"), message);
        return false;
    }

    bool times_valid = true;
    for (qint64 time : raw_times)
    {
        if (time <= 0)
        {
            times_valid = false;
            break;
        }
    }
    QVector<qint64> times;
    times.reserve(frames.size());
    int interval_ms = 500;
    if (times_valid && raw_times.last() > raw_times.first())
    {
        const qint64 base = raw_times.first();
        for (qint64 time : raw_times)
            times.push_back(time - base);
        const int gaps = std::max(1, static_cast<int>(frames.size()) - 1);
        interval_ms = static_cast<int>((times.last() - times.first()) / gaps);
        interval_ms = std::max(100, std::min(interval_ms, 5000));
    }
    else
    {
        for (int i = 0; i < frames.size(); ++i)
            times.push_back(static_cast<qint64>(i) * 500);
    }

    this->pauseScanPlayback();
    this->scanPlaybackFrames_ = std::move(frames);
    this->scanPlaybackTimesMs_ = std::move(times);
    this->scanPlaybackPath_ = path;
    const QJsonObject scan_metadata = reader.metadata();
    this->scanPlaybackBeamformerKey_ = MetadataBeamformerKey(scan_metadata);
    this->scanPlaybackBeamformerChannel_ = MetadataBeamformerChannel(scan_metadata);
    double scan_rate_hz = 0.0;
    for (const ScanFrame &scan_frame : frames)
    {
        if (scan_frame.sampleRateMilliHz > 0)
        {
            scan_rate_hz = scan_frame.sampleRateMilliHz / 1000.0;
            break;
        }
    }
    if (!(scan_rate_hz > 0.0))
    {
        double millihz = 0.0;
        if (ReadJsonDouble(scan_metadata, QStringLiteral("sample_rate_millihz"), &millihz) &&
            millihz > 0.0)
            scan_rate_hz = millihz / 1000.0;
    }
    if (!(scan_rate_hz > 0.0))
    {
        double hardware_fs = 0.0;
        if (ReadJsonDouble(scan_metadata, QStringLiteral("hardware_fs"), &hardware_fs) &&
            hardware_fs > 0.0)
            scan_rate_hz = hardware_fs;
    }
    this->scanPlaybackSampleRateHz_ = scan_rate_hz;
    double scan_lower_hz = 0.0;
    double scan_upper_hz = 0.0;
    const bool scan_lower_ok =
        ReadJsonDouble(scan_metadata, QStringLiteral("lower_frequency"), &scan_lower_hz) &&
        scan_lower_hz >= 0.0;
    const bool scan_upper_ok =
        ReadJsonDouble(scan_metadata, QStringLiteral("upper_frequency"), &scan_upper_hz) &&
        scan_upper_hz > 0.0;
    this->scanPlaybackLowerFrequencyHz_ = scan_lower_ok ? scan_lower_hz : 0.0;
    this->scanPlaybackUpperFrequencyHz_ = scan_upper_ok ? scan_upper_hz : 0.0;
    this->scanPlaybackBandwidthValid_ =
        scan_lower_ok && scan_upper_ok && scan_upper_hz > scan_lower_hz;
    this->scanPlaybackIndex_ = 0;
    this->scanPlaybackIntervalMs_ = interval_ms;
    this->scanPlaybackActive_ = true;
    this->scanPlaybackInfoBar_->setVisible(true);
    this->scanPlaybackBar_->setVisible(true);
    this->scanPlaybackFileLabel_->setText(QFileInfo(path).fileName());
    this->scanPlaybackFileLabel_->setToolTip(path);
    {
        const QSignalBlocker blocker(this->scanPlaybackSlider_);
        this->scanPlaybackSlider_->setRange(0, static_cast<int>(this->scanPlaybackFrames_.size() - 1));
        this->scanPlaybackSlider_->setValue(0);
    }
    this->tabs_->setCurrentIndex(1);
    this->showScanPlaybackFrame();

    this->logMessage(LOG("Scan playback loaded: %1 | %2 frames | ~%3 ms interval")
                         .arg(path)
                         .arg(this->scanPlaybackFrames_.size())
                         .arg(this->scanPlaybackIntervalMs_));
    this->logMessage(LOG("Scan playback beamformer: %1")
                         .arg(I18n::englishText(BeamformerDisplayText(
                             this->scanPlaybackBeamformerKey_,
                             this->scanPlaybackBeamformerChannel_))));
    if (reader.statistics().truncated)
        this->logMessage(LOG("Scan recording ends unexpectedly; loaded complete frames"));
    if (!reader.statistics().hasFooter)
        this->logMessage(LOG("Scan recording has no footer; the recording may not have stopped cleanly"));
    return true;
}

void beamedge::client::MainWindow::showScanPlaybackFrame()
{
    if (!this->scanPlaybackActive_ || this->scanPlaybackFrames_.isEmpty())
        return;
    this->scanPlaybackIndex_ = std::max(
        0, std::min(this->scanPlaybackIndex_,
                    static_cast<int>(this->scanPlaybackFrames_.size() - 1)));
    this->hemisphereWidget_->setScanFrame(this->scanPlaybackFrames_[this->scanPlaybackIndex_]);
    this->updateScanPlaybackUi();
}

void beamedge::client::MainWindow::updateScanPlaybackUi()
{
    if (!this->scanPlaybackActive_)
        return;
    this->updateScanPlaybackInfoBar();
    if (!this->scanPlaybackSlider_->isSliderDown())
    {
        const QSignalBlocker blocker(this->scanPlaybackSlider_);
        this->scanPlaybackSlider_->setValue(this->scanPlaybackIndex_);
    }
    QString text = I18N("帧 %1/%2")
                       .arg(this->scanPlaybackIndex_ + 1)
                       .arg(this->scanPlaybackFrames_.size());
    if (this->scanPlaybackIndex_ < this->scanPlaybackTimesMs_.size() &&
        !this->scanPlaybackTimesMs_.isEmpty())
    {
        text += QStringLiteral("  |  %1 / %2")
                    .arg(this->formatPlaybackTime(this->scanPlaybackTimesMs_[this->scanPlaybackIndex_]))
                    .arg(this->formatPlaybackTime(this->scanPlaybackTimesMs_.last()));
    }
    this->scanPlaybackTimeLabel_->setText(text);
    SetPlaybackPlayPauseIcon(this->scanPlaybackToggleButton_, this->scanPlaybackPlaying_);
}

void beamedge::client::MainWindow::onScanPlaybackToggle()
{
    if (!this->scanPlaybackActive_ || this->scanPlaybackFrames_.isEmpty())
        return;
    if (this->scanPlaybackPlaying_)
    {
        this->pauseScanPlayback();
        return;
    }
    if (this->scanPlaybackIndex_ >= static_cast<int>(this->scanPlaybackFrames_.size() - 1))
    {
        this->scanPlaybackIndex_ = 0;
        this->showScanPlaybackFrame();
    }
    this->scanPlaybackPlaying_ = true;
    this->scanPlaybackTimer_->start(this->scanPlaybackIntervalMs_);
    this->updateScanPlaybackUi();
}

void beamedge::client::MainWindow::pauseScanPlayback()
{
    if (this->scanPlaybackTimer_ != nullptr)
        this->scanPlaybackTimer_->stop();
    if (!this->scanPlaybackPlaying_)
        return;
    this->scanPlaybackPlaying_ = false;
    this->updateScanPlaybackUi();
}

void beamedge::client::MainWindow::onScanPlaybackTimer()
{
    if (!this->scanPlaybackActive_ || !this->scanPlaybackPlaying_)
        return;
    if (this->scanPlaybackIndex_ + 1 >= static_cast<int>(this->scanPlaybackFrames_.size()))
    {
        this->pauseScanPlayback();
        return;
    }
    ++this->scanPlaybackIndex_;
    this->showScanPlaybackFrame();
}

void beamedge::client::MainWindow::onScanPlaybackSliderMoved(int index)
{
    if (!this->scanPlaybackActive_)
        return;
    this->scanPlaybackIndex_ = index;
    this->showScanPlaybackFrame();
}

void beamedge::client::MainWindow::onScanPlaybackClose()
{
    this->exitScanPlayback();
}

void beamedge::client::MainWindow::exitScanPlayback()
{
    if (!this->scanPlaybackActive_)
        return;
    this->pauseScanPlayback();
    this->scanPlaybackActive_ = false;
    this->scanPlaybackBar_->setVisible(false);
    if (this->scanPlaybackInfoBar_ != nullptr)
        this->scanPlaybackInfoBar_->setVisible(false);
    this->scanPlaybackFileLabel_->clear();
    if (this->scanPlaybackBeamformerLabel_ != nullptr)
        this->scanPlaybackBeamformerLabel_->clear();
    if (this->scanPlaybackSampleRateLabel_ != nullptr)
        this->scanPlaybackSampleRateLabel_->clear();
    if (this->scanPlaybackBandwidthLabel_ != nullptr)
        this->scanPlaybackBandwidthLabel_->clear();
    this->scanPlaybackBeamformerKey_.clear();
    this->scanPlaybackBeamformerChannel_.clear();
    this->scanPlaybackSampleRateHz_ = 0.0;
    this->scanPlaybackLowerFrequencyHz_ = 0.0;
    this->scanPlaybackUpperFrequencyHz_ = 0.0;
    this->scanPlaybackBandwidthValid_ = false;
    this->scanPlaybackFrames_.clear();
    this->scanPlaybackTimesMs_.clear();
    this->scanPlaybackPath_.clear();
    this->scanPlaybackIndex_ = 0;
    {
        const QSignalBlocker blocker(this->scanPlaybackSlider_);
        this->scanPlaybackSlider_->setRange(0, 0);
        this->scanPlaybackSlider_->setValue(0);
    }
    this->scanPlaybackTimeLabel_->setText(I18N("帧 0/0"));

    if (this->hasScan_)
        this->hemisphereWidget_->setScanFrame(this->latestScan_);
    else
        this->hemisphereWidget_->clear();
    this->logMessage(LOG("Exited scan playback"));
}

beamedge::client::ScanFrame beamedge::client::MainWindow::currentScanFrame() const
{
    if (this->scanPlaybackActive_ &&
        this->scanPlaybackIndex_ >= 0 &&
        this->scanPlaybackIndex_ < this->scanPlaybackFrames_.size())
    {
        return this->scanPlaybackFrames_[this->scanPlaybackIndex_];
    }
    if (this->hasScan_)
        return this->latestScan_;
    return ScanFrame();
}

void beamedge::client::MainWindow::onExportScanCsv()
{
    const ScanFrame frame = this->currentScanFrame();
    if (frame.values.isEmpty())
    {
        this->logMessage(LOG("No scan data to export"));
        QMessageBox::warning(this, I18N("导出扫描 CSV"),
                             I18N("当前没有扫描数据"));
        return;
    }

    QString suggested;
    if (this->scanPlaybackActive_ && !this->scanPlaybackPath_.isEmpty())
    {
        const QFileInfo info(this->scanPlaybackPath_);
        suggested = info.absolutePath() + QLatin1Char('/') + info.completeBaseName() +
                    QStringLiteral("_frame%1.csv").arg(this->scanPlaybackIndex_ + 1);
    }
    else
    {
        suggested = QDir(this->recordingDirectoryPath()).filePath(
            QStringLiteral("scan_task%1_%2.csv")
                .arg(this->taskId_,
                     QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"))));
    }

    const QString path = QFileDialog::getSaveFileName(
        this, I18N("导出扫描 CSV"), suggested,
        I18N("CSV 文件 (*.csv);;所有文件 (*)"));
    if (path.isEmpty())
        return;

    QString error;
    if (!exportScanFrameToCsv(frame, path, &error))
    {
        this->logMessage(LOG("Scan CSV export failed: ") + error);
        QMessageBox::warning(this, I18N("导出扫描 CSV"), error);
        return;
    }
    this->logMessage(LOG("Scan CSV export complete: %1 | %2 points")
                         .arg(path)
                         .arg(frame.values.size()));
    this->statusBar()->showMessage(I18N("扫描 CSV 已保存: %1")
                                       .arg(QFileInfo(path).fileName()),
                                   5000);
}

void beamedge::client::MainWindow::onBeamDirectionPicked(double altDeg, double azDeg)
{
    this->altSpin_->setValue(altDeg);
    this->azSpin_->setValue(azDeg);
    this->hemisphereWidget_->setBeamDirection(altDeg, azDeg);
    this->logMessage(LOG("Pointing picked from heat map alt=%1 deg, az=%2 deg (click Apply pointing to send)")
                         .arg(altDeg, 0, 'f', 2)
                         .arg(azDeg, 0, 'f', 2));
}

void beamedge::client::MainWindow::onAutoFollowChanged(bool enabled)
{
    this->waveformWidget_->setAutoFollow(enabled);
}

void beamedge::client::MainWindow::onFreezeChanged(bool frozen)
{
    this->waveformWidget_->setFrozen(frozen);
}

void beamedge::client::MainWindow::onYModeChanged(int index)
{
    if (this->yFixedRangePanel_ != nullptr)
        this->yFixedRangePanel_->setVisible(index == 1);
    if (this->yZeroRangePanel_ != nullptr)
        this->yZeroRangePanel_->setVisible(index == 2);

    // Adaptive Y modes have no parameters, so they take effect immediately.
    if (index == 0 || index == 3)
    {
        this->waveformWidget_->setYMode(
            index == 3 ? WaveformWidget::YMode::ZeroCenterAdaptive
                       : WaveformWidget::YMode::Adaptive);
        this->appliedYMode_ = index;
        this->yApplyValid_ = true;
    }
    this->updateWaveformApplyFeedback();
}

void beamedge::client::MainWindow::onYRangeChanged()
{
    if (this->yModeCombo_ == nullptr)
        return;
    if (this->yModeCombo_->currentIndex() == 1 &&
        this->yMaxSpin_->value() <= this->yMinSpin_->value())
    {
        const QSignalBlocker blocker(this->yMaxSpin_);
        this->yMaxSpin_->setValue(this->yMinSpin_->value() + 1.0);
    }
    this->updateWaveformApplyFeedback();
}

void beamedge::client::MainWindow::onYViewChanged(int mode, double minimum, double maximum)
{
    if (this->yModeCombo_ == nullptr)
        return;
    const QSignalBlocker combo_blocker(this->yModeCombo_);
    const QSignalBlocker min_blocker(this->yMinSpin_);
    const QSignalBlocker max_blocker(this->yMaxSpin_);
    this->yModeCombo_->setCurrentIndex(mode);
    this->yFixedRangePanel_->setVisible(mode == 1);
    this->yZeroRangePanel_->setVisible(mode == 2);
    if (mode == 1)
    {
        this->yMinSpin_->setValue(minimum);
        this->yMaxSpin_->setValue(maximum);
    }
    this->updateWaveformApplyFeedback();
}

void beamedge::client::MainWindow::onApplyWindowSeconds()
{
    const double seconds = this->windowSecondsSpin_->value();
    this->waveformWidget_->setViewWindowSeconds(seconds);
    if (this->playbackActive_)
    {
        if (this->playbackRangeActive_)
            this->clearPlaybackRange();
        this->updatePlaybackView();
    }
    this->appliedWindowSeconds_ = seconds;
    this->windowApplyValid_ = true;
    this->updateWaveformApplyFeedback();
}

void beamedge::client::MainWindow::onApplyYAxis()
{
    if (this->yModeCombo_ == nullptr)
        return;
    const int mode = this->yModeCombo_->currentIndex();
    if (mode == 1)
    {
        double minimum = this->yMinSpin_->value();
        double maximum = this->yMaxSpin_->value();
        if (maximum <= minimum)
        {
            maximum = minimum + 1.0;
            const QSignalBlocker blocker(this->yMaxSpin_);
            this->yMaxSpin_->setValue(maximum);
        }
        this->appliedYMin_ = minimum;
        this->appliedYMax_ = maximum;
    }
    else if (mode == 2)
    {
        this->appliedYZero_ = this->yZeroRangeSpin_->value();
    }
    this->appliedYMode_ = mode;
    this->yApplyValid_ = true;
    this->waveformWidget_->setYMode(
        mode == 1 ? WaveformWidget::YMode::FixedRange
                  : (mode == 2 ? WaveformWidget::YMode::ZeroCenterFixed
                               : (mode == 3 ? WaveformWidget::YMode::ZeroCenterAdaptive
                                            : WaveformWidget::YMode::Adaptive)));
    if (mode == 1)
        this->waveformWidget_->setYFixedRange(this->appliedYMin_, this->appliedYMax_);
    else if (mode == 2)
        this->waveformWidget_->setYZeroRange(this->appliedYZero_);
    this->updateWaveformApplyFeedback();
}

void beamedge::client::MainWindow::updateWaveformApplyFeedback()
{
    if (this->windowApplyButton_ == nullptr || this->yApplyButton_ == nullptr)
        return;
    const bool window_applied =
        this->windowApplyValid_ &&
        SameValue(this->windowSecondsSpin_->value(), this->appliedWindowSeconds_);
    SetApplyButtonState(this->windowApplyButton_, I18N("应用"), I18N("应用中..."),
                        false, window_applied);

    const int y_mode = this->yModeCombo_->currentIndex();
    const bool y_needs_apply = y_mode == 1 || y_mode == 2;
    this->yApplyButton_->setVisible(y_needs_apply);
    bool y_applied = this->yApplyValid_ && y_mode == this->appliedYMode_;
    if (y_applied && this->appliedYMode_ == 1)
    {
        y_applied = SameValue(this->yMinSpin_->value(), this->appliedYMin_) &&
                    SameValue(this->yMaxSpin_->value(), this->appliedYMax_);
    }
    else if (y_applied && this->appliedYMode_ == 2)
    {
        y_applied = SameValue(this->yZeroRangeSpin_->value(), this->appliedYZero_);
    }
    SetApplyButtonState(this->yApplyButton_, I18N("应用"), I18N("应用中..."),
                        false, y_applied);
}

void beamedge::client::MainWindow::onResetView()
{
    if (this->playbackActive_)
    {
        this->pausePlayback();
        this->clearPlaybackRange();
        if (this->spectrumWidget_ != nullptr)
            this->spectrumWidget_->resetFrequencyZoom();
        this->playheadSample_ = 0;
        this->waveformWidget_->setPlayheadSample(0, true);
        this->waveformWidget_->setViewRange(
            0, std::max<qint64>(16, this->playbackTotalSamples_));
        this->updatePlaybackUi();
        this->statusBar()->showMessage(I18N("已恢复完整回放视图"), 3000);
        return;
    }
    this->autoFollowCheck_->setCheckedImmediately(true);
    this->waveformWidget_->resetView();
}

void beamedge::client::MainWindow::onWindowSecondsEdited(double seconds)
{
    Q_UNUSED(seconds);
    this->updateWaveformApplyFeedback();
}

void beamedge::client::MainWindow::onSpectrumToggled(bool enabled)
{
    if (this->spectrumCard_ == nullptr || this->spectrumWidget_ == nullptr)
        return;
    this->spectrumCard_->setVisible(enabled);
    SetButtonAccent(this->spectrumToggleButton_, enabled);
    SetButtonIcon(this->spectrumToggleButton_, QStringLiteral("spectrum"),
                  enabled ? kIconOnAccent : kIconIdle);
    if (this->spectrumAction_ != nullptr &&
        this->spectrumAction_->isChecked() != enabled)
    {
        const QSignalBlocker blocker(this->spectrumAction_);
        this->spectrumAction_->setChecked(enabled);
    }
    if (enabled)
    {
        if (this->wavePlotSplitter_ != nullptr)
            this->wavePlotSplitter_->setSizes({500, 500});
        this->lastSpectrumUpdateMs_ = 0;
        this->updateSpectrum();
    }
    else
    {
        if (this->spectrumPlotExpanded_)
            this->setSpectrumPlotExpanded(false);
        this->spectrumWidget_->clear();
        if (this->stftWidget_ != nullptr)
            this->stftWidget_->clear();
    }
}

void beamedge::client::MainWindow::updateSpectrum()
{
    if (this->spectrumCard_ == nullptr || this->spectrumWidget_ == nullptr ||
        this->stftWidget_ == nullptr || !this->spectrumCard_->isVisible())
        return;

    this->updateStftIntervalLimit();
    const bool playback = this->playbackActive_;
    const bool stft_mode = playback && this->spectrumTabs_ != nullptr &&
                           this->spectrumTabs_->currentIndex() == 1;
    SpectrumWidget *widget = stft_mode ? this->stftWidget_ : this->spectrumWidget_;

    const WaveformBuffer *buffer = playback ? &this->playbackBuffer_
                                            : &this->waveformBuffer_;
    const double rate = buffer->sampleRateHz();
    if (rate <= 0.0 || buffer->count() <= 0)
    {
        widget->clear();
        return;
    }

    const qint64 first = buffer->firstSampleIndex();
    const qint64 last = buffer->lastSampleIndex();
    const qint64 view_span = std::max<qint64>(1, this->waveformWidget_->viewSpanSamples());
    qint64 view_end = std::min<qint64>(
        last, this->waveformWidget_->viewStartSamples() + std::max<qint64>(1, view_span));
    if (view_end <= first)
        view_end = last;
    const qint64 window_start = std::max<qint64>(
        first, this->waveformWidget_->viewStartSamples());
    const qint64 valid_points = std::max<qint64>(0, view_end - window_start);

    qint64 start = window_start;
    qint64 end = view_end;
    if (!playback)
    {
        // Runtime: fixed 0.5 s window ending at the latest visible sample.
        const qint64 live_span = std::max<qint64>(
            2, static_cast<qint64>(std::llround(rate / 2.0)));
        if (view_end - first < live_span)
        {
            widget->setStatusMessage(I18N("数据过少"));
            return;
        }
        const qint64 span = std::min<qint64>(SpectrumWidget::kMaxInputSamples, live_span);
        start = std::max<qint64>(first, view_end - span);
    }
    else if (stft_mode)
    {
        // Playback STFT uses the same full time range as the waveform.
    }
    else
    {
        if (view_span < 256)
        {
            widget->setStatusMessage(I18N("数据过少"));
            return;
        }
        if (valid_points < 16)
            return;
        // Playback: analyse the whole displayed time range (at least 256 points).
        const qint64 window_points = std::max<qint64>(256, view_span);
        const qint64 fft_span = std::min<qint64>(
            SpectrumWidget::kMaxInputSamples,
            std::min<qint64>(valid_points, window_points));
        start = std::max<qint64>(window_start, view_end - fft_span);
    }
    if (end <= start)
        return;

    QVector<float> samples;
    buffer->copyRange(start, end, &samples);
    if (samples.size() < 16)
        return;
    if (stft_mode)
        widget->setTimeOffsetSeconds(static_cast<double>(start) / rate);
    widget->setInput(samples, rate);
}

void beamedge::client::MainWindow::applySpectrumSettings()
{
    if (this->spectrumWidget_ == nullptr)
        return;

    if (this->spectrumWindowCombo_ != nullptr)
    {
        this->spectrumWidget_->setWindow(
            static_cast<SpectrumWindow>(this->spectrumWindowCombo_->currentData().toInt()));
    }
    const bool playback = this->playbackActive_;
    const bool resample = playback && this->spectrumResampleButton_ != nullptr &&
                          this->spectrumResampleButton_->isChecked();
    this->spectrumWidget_->setRemoveDc(true);
    this->spectrumWidget_->setResampleRate(resample ? this->spectrumResampleRateHz_ : 0.0);
    this->spectrumWidget_->setDisplayMode(SpectrumDisplayMode::Spectrum);
    this->updateSpectrum();
}

void beamedge::client::MainWindow::applyStftSettings()
{
    if (this->stftWidget_ == nullptr)
        return;
    if (this->stftWindowCombo_ != nullptr)
    {
        this->stftWidget_->setWindow(
            static_cast<SpectrumWindow>(this->stftWindowCombo_->currentData().toInt()));
    }
    this->stftWidget_->setRemoveDc(true);
    this->stftWidget_->setResampleRate(0.0);
    this->stftWidget_->setDisplayMode(SpectrumDisplayMode::Stft);
    if (this->stftOverlapCombo_ != nullptr)
    {
        const int overlap = this->stftOverlapCombo_->currentData().toInt();
        this->stftWidget_->setStftOverlap(overlap / 100.0);
    }
    this->updateStftIntervalLimit();
    if (this->stftIntervalSpin_ != nullptr)
        this->stftWidget_->setStftIntervalSeconds(this->stftIntervalSpin_->value() / 1000.0);
    this->stftSettingsDirty_ = false;
    this->updateStftApplyState();
    this->updateSpectrum();
}

void beamedge::client::MainWindow::updateSpectrumResampleApplyState()
{
    if (this->spectrumResampleApplyButton_ == nullptr)
        return;
    const bool active = this->spectrumResampleButton_ != nullptr &&
                        this->spectrumResampleButton_->isChecked();
    const bool dirty = active && this->spectrumResampleSpin_ != nullptr &&
                       std::abs(this->spectrumResampleSpin_->value() -
                                this->spectrumResampleRateHz_) > 1e-9;
    if (dirty)
        this->spectrumResampleApplyButton_->setIcon(QIcon());
    else
        SetButtonIcon(this->spectrumResampleApplyButton_, QStringLiteral("apply"),
                      kIconOnAccent);
}

void beamedge::client::MainWindow::updateStftApplyState()
{
    if (this->stftApplyButton_ == nullptr)
        return;
    if (this->stftSettingsDirty_)
        this->stftApplyButton_->setIcon(QIcon());
    else
        SetButtonIcon(this->stftApplyButton_, QStringLiteral("apply"), kIconOnAccent);
}

void beamedge::client::MainWindow::updateStftIntervalLimit()
{
    if (this->stftIntervalSpin_ == nullptr)
        return;
    const double fs = this->playbackActive_ && this->playbackSampleRateHz_ > 0.0
                          ? this->playbackSampleRateHz_
                          : this->currentSampleRateHz();
    if (fs <= 0.0)
        return;
    const double overlap = this->stftOverlapCombo_ != nullptr
                               ? this->stftOverlapCombo_->currentData().toInt() / 100.0
                               : 0.5;
    const int max_ms = std::max(1, std::min(1000, static_cast<int>(std::floor(
        SpectrumWidget::kMaxStftFrameSize * 1000.0 / fs))));
    const int old_value = this->stftIntervalSpin_->value();
    this->stftIntervalSpin_->setMaximum(max_ms);
    if (old_value > max_ms && this->stftWidget_ != nullptr)
    {
        this->stftWidget_->setStftIntervalSeconds(
            this->stftIntervalSpin_->value() / 1000.0);
    }
    if (this->stftWidget_ != nullptr)
    {
        int frame_size = std::max(16, static_cast<int>(std::llround(
            this->stftIntervalSpin_->value() / 1000.0 * fs)));
        frame_size = std::min(frame_size, SpectrumWidget::kMaxStftFrameSize);
        const int hop = std::max(1, static_cast<int>(std::llround(
            frame_size * (1.0 - overlap))));
        this->stftWidget_->setStftInfoText(
            I18N("窗 %1 点, 帧移 %2 点, Δf %3 Hz")
                .arg(frame_size)
                .arg(hop)
                .arg(fs / frame_size, 0, 'f', 2));
    }
}

void beamedge::client::MainWindow::setSpectrumPlotExpanded(bool expanded)
{
    if (this->wavePlotSplitter_ == nullptr || this->spectrumCard_ == nullptr)
        return;
    if (expanded && !this->spectrumCard_->isVisible() &&
        this->spectrumToggleButton_ != nullptr)
        this->spectrumToggleButton_->setChecked(true);
    if (expanded == this->spectrumPlotExpanded_)
        return;
    QWidget *wave_card = this->wavePlotSplitter_->widget(0);
    if (expanded)
    {
        this->savedPlotSplitterSizes_ = this->wavePlotSplitter_->sizes();
        this->spectrumPlotExpanded_ = true;
        if (wave_card != nullptr)
            wave_card->setVisible(false);
        this->wavePlotSplitter_->setSizes({0, 10000});
    }
    else
    {
        this->spectrumPlotExpanded_ = false;
        if (wave_card != nullptr)
            wave_card->setVisible(true);
        if (!this->savedPlotSplitterSizes_.isEmpty())
            this->wavePlotSplitter_->setSizes(this->savedPlotSplitterSizes_);
    }
    this->updateSpectrumExpandButtons();
}

void beamedge::client::MainWindow::updateSpectrumExpandButtons()
{
    const auto update_one = [this](QPushButton *button)
    {
        if (button == nullptr)
            return;
        const QSignalBlocker blocker(button);
        button->setChecked(this->spectrumPlotExpanded_);
        button->setText(this->spectrumPlotExpanded_ ? I18N("收起") : I18N("展开"));
    };
    update_one(this->spectrumExpandButton_);
    update_one(this->stftExpandButton_);
    if (this->expandPlotAction_ != nullptr)
    {
        const QSignalBlocker blocker(this->expandPlotAction_);
        this->expandPlotAction_->setChecked(this->spectrumPlotExpanded_);
    }
}

void beamedge::client::MainWindow::updateSpectrumControls()
{
    if (this->spectrumPlaybackControls_ != nullptr)
        this->spectrumPlaybackControls_->setVisible(this->playbackActive_);
    if (this->spectrumZoomControls_ != nullptr)
        this->spectrumZoomControls_->setVisible(this->playbackActive_);
    if (this->spectrumTabs_ != nullptr)
    {
        this->spectrumTabs_->setTabVisible(1, this->playbackActive_);
        if (!this->playbackActive_ && this->spectrumTabs_->currentIndex() == 1)
            this->spectrumTabs_->setCurrentIndex(0);
    }
    this->updateSpectrumZoomButtons();
}

void beamedge::client::MainWindow::updateSpectrumZoomButtons()
{
    const bool zoomed = this->spectrumWidget_ != nullptr &&
                        this->spectrumWidget_->frequencyZoomActive();
    if (this->spectrumZoomOutButton_ != nullptr)
        this->spectrumZoomOutButton_->setEnabled(zoomed);
    if (this->spectrumResetZoomButton_ != nullptr)
        this->spectrumResetZoomButton_->setEnabled(zoomed);
}

void beamedge::client::MainWindow::setConnectingUi(bool connecting)
{
    if (!connecting)
        return;
    if (this->restartServerButton_ != nullptr)
        this->restartServerButton_->setEnabled(false);
    this->updateConnectionStatus(I18N("连接中..."));
    this->updateConnectionButtons();
}

bool beamedge::client::MainWindow::serverReady() const
{
    return this->connected_ && this->identityConfirmed_;
}

bool beamedge::client::MainWindow::boardOnline() const
{
    return this->connected_ || this->serverReady() || this->updaterOnline_;
}

bool beamedge::client::MainWindow::standbyHoldsControl() const
{
    return this->standbyState_ == QStringLiteral("entering_standby") ||
           this->standbyState_ == QStringLiteral("standby") ||
           this->standbyState_ == QStringLiteral("exiting_standby") ||
           this->standbyState_ == QStringLiteral("restarting_fpga");
}

void beamedge::client::MainWindow::startBoardMonitor()
{
    if (this->boardMonitorActive_)
    {
        this->updateBoardMonitorTimer();
        return;
    }
    this->boardMonitorActive_ = true;
    this->updateBoardMonitorTimer();
    this->pollBoardStatus();
}

void beamedge::client::MainWindow::stopBoardMonitor()
{
    this->boardMonitorActive_ = false;
    this->updaterGatePending_ = false;
    if (this->boardMonitorTimer_ != nullptr)
        this->boardMonitorTimer_->stop();
    if (this->standbyClient_ != nullptr && this->standbyClient_->isActive())
        this->standbyClient_->cancel();
    this->updaterOnline_ = false;
    this->standbyState_.clear();
    this->standbyStatusErrorLogged_ = false;
    this->updateServiceStatusIndicators();
}

void beamedge::client::MainWindow::pollBoardStatus()
{
    if (!this->boardMonitorActive_ || this->boardMonitorPaused_ ||
        this->closing_ || this->reconnectSuppressed_ ||
        this->standbyClient_ == nullptr)
        return;
    if (this->standbyClient_->isActive())
        return;
    const QString host = this->currentHost_.isEmpty() ? this->config_.host
                                                      : this->currentHost_;
    if (host.isEmpty())
        return;
    this->standbyClient_->request(host, this->config_.updatePort,
                                  QStringLiteral("get_standby_status"),
                                  QJsonObject(), 3000);
}

void beamedge::client::MainWindow::updateBoardMonitorTimer()
{
    if (this->boardMonitorTimer_ == nullptr)
        return;
    if (!this->boardMonitorActive_ || this->boardMonitorPaused_ ||
        this->closing_ || this->reconnectSuppressed_)
    {
        this->boardMonitorTimer_->stop();
        return;
    }
    int interval = 2000;
    if (StandbyStateTransitioning(this->standbyState_))
        interval = 300;
    else if (!this->updaterOnline_ || !this->serverReady() ||
             this->standbyState_ == QStringLiteral("standby"))
        interval = 1000;
    if (this->boardMonitorTimer_->interval() != interval)
        this->boardMonitorTimer_->setInterval(interval);
    if (!this->boardMonitorTimer_->isActive())
        this->boardMonitorTimer_->start();
}

void beamedge::client::MainWindow::applyStandbyStateUpdate(const QString &newState,
                                                           bool updaterReachable)
{
    const QString old_state = this->standbyState_;
    const bool old_updater_online = this->updaterOnline_;
    this->updaterOnline_ = updaterReachable;
    this->standbyState_ = newState;

    if (this->standbyHoldsControl())
    {
        if (this->reconnectTimer_ != nullptr)
            this->reconnectTimer_->stop();
        this->reconnectAttempt_ = 0;
    }

    const bool standby_was_active =
        old_state == QStringLiteral("entering_standby") ||
        old_state == QStringLiteral("standby") ||
        old_state == QStringLiteral("exiting_standby") ||
        old_state == QStringLiteral("restarting_fpga") ||
        old_state == QStringLiteral("error");

    if (this->updaterGateRequired_ && this->connectionRequested_)
    {
        if (!updaterReachable)
        {
            this->updaterGatePending_ = true;
            if (this->reconnectTimer_ != nullptr)
                this->reconnectTimer_->stop();
            this->reconnectAttempt_ = 0;
        }
        else if (this->standbyHoldsControl())
        {
            this->updaterGatePending_ = false;
            if (this->reconnectTimer_ != nullptr)
                this->reconnectTimer_->stop();
            this->reconnectAttempt_ = 0;
        }
        else
        {
            const bool was_pending = this->updaterGatePending_;
            this->updaterGatePending_ = false;
            if (!this->connected_ && !this->connecting_ &&
                !this->currentHost_.isEmpty() && this->currentPort_ != 0)
            {
                if (was_pending)
                {
                    this->logMessage(LOG("Updater service online and board is not in standby; connecting control port"));
                    const QString source = this->connectSource_.isEmpty()
                                               ? I18N("连接板卡")
                                               : this->connectSource_;
                    if (!this->startConnection(this->currentHost_, this->currentPort_,
                                               source, false))
                    {
                        this->scheduleReconnect(I18N("连接控制服务"));
                    }
                }
                else if (newState == QStringLiteral("running") && standby_was_active &&
                         !this->reconnectSuppressed_ && this->config_.autoReconnect &&
                         this->boardMonitorActive_)
                {
                    this->reconnectAttempt_ = 0;
                    this->logMessage(LOG("Standby exited; resuming control connection"));
                    this->scheduleReconnect(I18N("待机已退出"));
                }
                else if (newState == QStringLiteral("error") &&
                         old_state != QStringLiteral("error") &&
                         !this->reconnectSuppressed_ && this->config_.autoReconnect &&
                         this->boardMonitorActive_)
                {
                    this->scheduleReconnect(I18N("待机模式错误"));
                }
            }
        }
    }
    else if (old_state != newState || old_updater_online != updaterReachable)
    {
        if (newState == QStringLiteral("running") && standby_was_active &&
            updaterReachable && !this->connected_ && !this->connecting_ &&
            !this->reconnectSuppressed_ && this->config_.autoReconnect &&
            this->boardMonitorActive_ && !this->currentHost_.isEmpty() &&
            this->currentPort_ != 0)
        {
            this->reconnectAttempt_ = 0;
            this->logMessage(LOG("Standby exited; resuming control connection"));
            this->scheduleReconnect(I18N("待机已退出"));
        }
        else if (newState == QStringLiteral("error") && old_state != QStringLiteral("error") &&
                 !this->connected_ && !this->connecting_ &&
                 !this->reconnectSuppressed_ && this->config_.autoReconnect &&
                 this->boardMonitorActive_ && !this->currentHost_.isEmpty() &&
                 this->currentPort_ != 0)
        {
            this->scheduleReconnect(I18N("待机模式错误"));
        }
    }

    this->updateBoardMonitorTimer();
    this->updateConnectionButtons();
    this->refreshConnectionStatusDisplay();
    this->updateConnectSpinnerState();
}

void beamedge::client::MainWindow::refreshConnectionStatusDisplay()
{
    if (this->connectionLabel_ == nullptr)
        return;
    QString text = this->connectionDetail_;
    if (text.isEmpty())
        text = this->connected_ ? I18N("已连接") : I18N("未连接");
    bool online = this->serverReady();
    if (!this->connected_ && this->updaterGateRequired_ &&
        this->connectionRequested_ && !this->updaterOnline_)
    {
        text = I18N("正在连接升级服务...");
    }
    else if (!this->connected_ && this->updaterOnline_)
    {
        online = true;
        if (this->standbyState_ == QStringLiteral("entering_standby"))
            text = I18N("板卡在线 (正在进入待机...)");
        else if (this->standbyState_ == QStringLiteral("standby"))
            text = I18N("板卡在线 (待机中)");
        else if (this->standbyState_ == QStringLiteral("exiting_standby"))
            text = I18N("板卡在线 (正在退出待机...)");
        else if (this->standbyState_ == QStringLiteral("restarting_fpga"))
            text = I18N("板卡在线 (正在重启 FPGA...)");
        else if (this->connecting_)
            text = I18N("板卡在线 (正在连接控制服务...)");
        else
            text = I18N("板卡在线 (仅升级服务)");
    }
    this->connectionLabel_->setText(I18N("连接状态: %1").arg(text));
    QPalette palette = this->connectionLabel_->palette();
    palette.setColor(QPalette::WindowText,
                     online ? QColor(21, 128, 61) : QColor(180, 83, 9));
    this->connectionLabel_->setPalette(palette);

    if (this->serverInfoLabel_ != nullptr)
    {
        if (!this->connected_ && this->updaterOnline_)
        {
            const QString host = this->currentHost_.isEmpty() ? this->config_.host
                                                              : this->currentHost_;
            this->serverInfoLabel_->setText(
                I18N("板卡: %1 (升级服务在线)").arg(host));
        }
        else if (!this->connected_ && !this->updaterOnline_)
        {
            this->serverInfoLabel_->clear();
        }
    }
    this->updateServiceStatusIndicators();
}

void beamedge::client::MainWindow::updateServiceStatusIndicators()
{
    if (this->updaterStatusIcon_ == nullptr ||
        this->updaterStatusLabel_ == nullptr ||
        this->mainServerStatusIcon_ == nullptr ||
        this->mainServerStatusLabel_ == nullptr)
        return;

    const bool dark = beamedge::client::darkTheme();
    const QColor online_color = dark ? QColor(63, 185, 80) : QColor(26, 127, 55);
    const QColor standby_color = dark ? QColor(210, 153, 34) : QColor(154, 103, 0);
    const QColor offline_color = dark ? QColor(118, 121, 125) : QColor(150, 150, 150);

    const bool updater_online = this->updaterOnline_;
    const QString updater_status = updater_online ? I18N("运行") : I18N("离线");
    const QColor updater_color = updater_online ? online_color : offline_color;
    const QString updater_tooltip =
        I18N("升级服务器 (端口 %1): %2").arg(this->config_.updatePort).arg(updater_status);
    this->updaterStatusIcon_->setPixmap(
        beamedge::client::makeSvgIcon(QStringLiteral(":/icons/action/updater.svg"),
                                      updater_color, 15)
            .pixmap(QSize(15, 15)));
    this->updaterStatusIcon_->setToolTip(updater_tooltip);
    this->updaterStatusLabel_->setText(updater_status);
    this->updaterStatusLabel_->setToolTip(updater_tooltip);
    this->updaterStatusLabel_->setStyleSheet(
        QStringLiteral("font-size: 12px; color: %1;").arg(updater_color.name()));

    const bool main_online = this->connected_ || this->serverReady();
    const bool standby = this->standbyHoldsControl();
    const QString main_status = main_online ? I18N("运行")
                                            : (standby ? I18N("待机") : I18N("离线"));
    const QColor main_color = main_online ? online_color
                                          : (standby ? standby_color : offline_color);
    const quint16 main_port = this->currentPort_ != 0 ? this->currentPort_ : this->config_.port;
    const QString main_tooltip =
        I18N("主服务器 (端口 %1): %2").arg(main_port).arg(main_status);
    this->mainServerStatusIcon_->setPixmap(
        beamedge::client::makeSvgIcon(QStringLiteral(":/icons/action/server.svg"),
                                      main_online ? online_color : offline_color, 15)
            .pixmap(QSize(15, 15)));
    this->mainServerStatusIcon_->setToolTip(main_tooltip);
    this->mainServerStatusLabel_->setText(main_status);
    this->mainServerStatusLabel_->setToolTip(main_tooltip);
    this->mainServerStatusLabel_->setStyleSheet(
        QStringLiteral("font-size: 12px; color: %1;").arg(main_color.name()));
}

void beamedge::client::MainWindow::updateConnectionButtons()
{
    if (this->boardButton_ != nullptr)
    {
        const bool spinning = this->connectSpinnerTimer_ != nullptr &&
                              this->connectSpinnerTimer_->isActive();
        const bool waiting_updater = this->updaterGatePending_ &&
                                     !this->boardOnline();
        if (waiting_updater)
        {
            this->boardButton_->setText(I18N("取消"));
            this->boardButton_->setToolTip(I18N("等待升级服务响应; 点击取消连接."));
            if (!spinning)
                SetButtonIcon(this->boardButton_, QStringLiteral("disconnect"), kIconOnAccent);
        }
        else if (this->connecting_ && !this->boardOnline())
        {
            this->boardButton_->setText(I18N("连接板卡 ..."));
            this->boardButton_->setToolTip(I18N("正在连接服务器..."));
            if (!spinning)
                SetButtonIcon(this->boardButton_, QStringLiteral("link"), kIconOnAccent);
        }
        else if (this->boardOnline())
        {
            this->boardButton_->setText(I18N("断开"));
            this->boardButton_->setToolTip(
                (this->serverReady() || this->connected_)
                    ? I18N("断开当前服务器连接.")
                    : I18N("板卡通过升级服务在线; 点击断开并停止自动重连."));
            if (!spinning)
                SetButtonIcon(this->boardButton_, QStringLiteral("disconnect"), kIconOnAccent);
        }
        else
        {
            this->boardButton_->setText(I18N("连接板卡"));
            this->boardButton_->setToolTip(
                I18N("连接板卡 %1:%2 (可在设置中修改)")
                    .arg(this->config_.host)
                    .arg(this->config_.port));
            if (!spinning)
                SetButtonIcon(this->boardButton_, QStringLiteral("link"), kIconOnAccent);
        }
        this->boardButton_->setEnabled(!this->connecting_ ||
                                       this->boardOnline() || waiting_updater);
    }
    if (this->restartServerButton_ != nullptr)
    {
        const bool recording_locked = this->recordingUi_ || this->scanRecordingUi_;
        this->restartServerButton_->setText(
            this->restartServerPending_ ? I18N("重启中...") : I18N("重启服务器"));
        this->restartServerButton_->setEnabled(this->serverReady() &&
                                               !this->restartServerPending_ &&
                                               !recording_locked);
        this->restartServerButton_->setToolTip(
            this->restartServerPending_
                ? I18N("等待服务器重启并重新连接...")
                : (recording_locked
                       ? I18N("录制中不可停止或重启波束形成器, 请先停止录制.")
                       : I18N("重启服务器进程以重新加载配置文件和模型; 会断开当前连接并自动重连.")));
    }
    this->updateServiceStatusIndicators();
}

void beamedge::client::MainWindow::setConnectedUi(bool connected)
{
    Q_UNUSED(connected);
    this->updateConnectionButtons();
    const bool controls = this->serverReady();
    this->fsSpin_->setEnabled(controls);
    this->beamformerCombo_->setEnabled(controls);
    this->altSpin_->setEnabled(controls);
    this->azSpin_->setEnabled(controls);
    this->startButton_->setEnabled(controls && !this->runCommandPending_);
    this->resetButton_->setEnabled(controls);
    this->updateApplyFeedback();
    this->updateScanControlsUi();
    this->updateRecordingUi();
    this->updateScanRecordingUi();
}

void beamedge::client::MainWindow::updateConnectionStatus(const QString &detail)
{
    this->connectionDetail_ = detail;
    this->refreshConnectionStatusDisplay();
}

void beamedge::client::MainWindow::updateConnectSpinner()
{
    if (this->boardButton_ == nullptr)
        return;
    this->connectSpinnerAngle_ = (this->connectSpinnerAngle_ + 30) % 360;
    QPixmap pixmap(16, 16);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(kIconOnAccent, 2.0);
    pen.setCapStyle(Qt::RoundCap);
    painter.setPen(pen);
    painter.drawArc(QRectF(2.0, 2.0, 12.0, 12.0),
                    -this->connectSpinnerAngle_ * 16, 280 * 16);
    painter.end();
    this->boardButton_->setIcon(QIcon(pixmap));
}

void beamedge::client::MainWindow::updateConnectSpinnerState()
{
    if (this->connectSpinnerTimer_ == nullptr)
        return;
    const bool spinning = this->connecting_ ||
                          (this->reconnectTimer_ != nullptr && this->reconnectTimer_->isActive());
    if (spinning)
    {
        if (!this->connectSpinnerTimer_->isActive())
        {
            this->connectSpinnerAngle_ = 0;
            this->connectSpinnerTimer_->start();
        }
        this->updateConnectSpinner();
        return;
    }
    this->connectSpinnerTimer_->stop();
    SetButtonIcon(this->boardButton_,
                  this->boardOnline() ? QStringLiteral("disconnect")
                                      : QStringLiteral("link"),
                  kIconOnAccent);
}

void beamedge::client::MainWindow::clearData()
{
    this->waveformBuffer_.clear();
    this->waveformWidget_->update();
    if (!this->scanPlaybackActive_)
        this->hemisphereWidget_->clear();
    this->latestScan_ = ScanFrame();
    this->hasScan_ = false;
    this->lastBeamSequence_ = -1;
    this->lastScanSequence_ = -1;
    this->lastInferenceSequence_ = -1;
    this->sequenceDropped_ = 0;
    this->runCommandPending_ = false;
    this->faultIdentity_ = -1;
    this->faultValid_ = false;
    this->latestInference_ = InferenceFrame();
    this->hasInference_ = false;
    this->inferenceTensorLength_ = 0;
    this->lastInferenceWarnLength_ = -1;
    this->inferenceQueue_->clear();
    if (this->inferenceBarWidget_ != nullptr)
    {
        this->inferenceBarWidget_->clear();
        this->inferenceBarWidget_->setExpectedLength(0);
    }
    this->framesSinceStatus_ = 0;
    this->lastScanFrames_ = this->scanQueue_ != nullptr ? this->scanQueue_->pushed() : 0;
    if (this->scanRateLabel_ != nullptr)
        this->scanRateLabel_->setText(I18N("扫描帧率: -"));
    this->statusWindowStartMs_ = QDateTime::currentMSecsSinceEpoch();
    this->waveformBuffer_.configure(
        this->liveSampleRateForConfigured(this->algorithmValues_.samplingFrequency),
        this->config_.historySeconds);
    if (!this->playbackActive_)
        this->waveformWidget_->resetView();
    this->updateStatusLabels();
}

void beamedge::client::MainWindow::updateStatusLabels()
{
    this->updateRunButton();
    this->runningLabel_->setText(I18N("运行: %1").arg(this->deviceRunning_ ? I18N("是") : I18N("否")));
    this->inferenceLabel_->setText(I18N("推理: %1").arg(this->inferenceReady_ ? I18N("可用") : I18N("未就绪")));
    this->protocolLabel_->setText(
        I18N("协议版本: %1")
            .arg(this->serverProtocol_.isEmpty() ? QStringLiteral("1") : this->serverProtocol_));
    if (this->connected_)
    {
        if (this->faultValid_ && this->faultIdentity_ >= 0)
            this->faultLabel_->setText(I18N("故障ID: %1").arg(this->faultIdentity_));
        else
            this->faultLabel_->setText(I18N("故障ID: 无有效推理"));
    }
    else
    {
        this->faultLabel_->setText(I18N("故障ID: -"));
    }

    if (!this->connected_)
    {
        this->scanStatusLabel_->setText(I18N("扫描: -"));
    }
    else if (!this->scanEnabled_)
    {
        this->scanStatusLabel_->setText(I18N("扫描: 未开启"));
    }
    else if (this->hasScan_)
    {
        this->scanStatusLabel_->setText(I18N("扫描: 已开启"));
    }
    else
    {
        this->scanStatusLabel_->setText(I18N("扫描: 等待数据"));
    }
}

void beamedge::client::MainWindow::updateRecordingUi()
{
    this->recordButton_->setText(this->recordingFinalizing_
                                     ? I18N("保存中...")
                                     : (this->recordingUi_ ? I18N("停止录制")
                                                           : I18N("开始录制")));
    SetButtonAccent(this->recordButton_, true);
    SetButtonIcon(this->recordButton_, QStringLiteral("record"),
                  this->recordingUi_ ? kIconRecording : kIconOnAccent);
    this->recordButton_->setEnabled(this->serverReady() && !this->recordingFinalizing_);
    if (this->recordAction_ != nullptr)
        this->recordAction_->setEnabled(this->recordButton_->isEnabled());
    if (this->recordingUi_ || this->scanRecordingUi_)
    {
        if (!this->recordPulseTimer_->isActive())
            this->recordPulseTimer_->start();
    }
    else
    {
        this->recordPulseTimer_->stop();
        this->recordButton_->setStyleSheet(QString());
        if (this->scanRecordButton_ != nullptr)
            this->scanRecordButton_->setStyleSheet(QString());
    }
    this->updateApplyFeedback();
    this->updateConnectionButtons();
    this->updateRunButton();
}

void beamedge::client::MainWindow::updateRecordPulse()
{
    const bool bf_recording = this->recordingUi_;
    const bool scan_recording = this->scanRecordingUi_;
    if (!bf_recording && !scan_recording)
    {
        this->recordPulseTimer_->stop();
        if (this->recordButton_ != nullptr)
            this->recordButton_->setStyleSheet(QString());
        if (this->scanRecordButton_ != nullptr)
            this->scanRecordButton_->setStyleSheet(QString());
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const double period_ms = 1500.0;
    const QColor base = beamedge::client::darkTheme() ? QColor(150, 150, 150)
                                                   : QColor(70, 70, 70);
    const QColor highlight(196, 62, 62);
    const auto apply = [&](QPushButton *button, bool active, qint64 start_ms)
    {
        if (button == nullptr)
            return;
        if (!active)
        {
            button->setStyleSheet(QString());
            return;
        }
        const double phase = std::fmod(static_cast<double>(now - start_ms), period_ms) /
                             period_ms;
        const double pulse = 0.5 - 0.5 * std::cos(2.0 * kPi * phase);
        const QColor color = BlendColor(base, highlight, 0.55 * pulse);
        button->setStyleSheet(
            QStringLiteral("QPushButton { background-color: %1; border-color: %1; }")
                .arg(color.name()));
    };
    apply(this->recordButton_, bf_recording, this->recordingStartedMs_);
    apply(this->scanRecordButton_, scan_recording, this->scanRecordingStartedMs_);
}

void beamedge::client::MainWindow::updateScanControlsUi()
{
    if (this->scanToggleButton_ == nullptr)
        return;
    const bool shown = this->scanTogglePending_ ? this->scanToggleDesired_
                                                : this->scanEnabled_;
    this->scanToggleButton_->setCheckedImmediately(shown);
    this->scanToggleButton_->setEnabled(this->serverReady());
    const QString tooltip =
        shown
            ? I18N("关闭空间扫描. 如需重新配置扫描参数, 请先关闭扫描再开启.")
            : I18N("开启空间扫描.");
    this->scanToggleButton_->setToolTip(tooltip);
    if (this->scanToggleLabel_ != nullptr)
        this->scanToggleLabel_->setToolTip(tooltip);
}

void beamedge::client::MainWindow::updateThreeDView(bool enabled)
{
    if (this->threeDButton_ == nullptr || this->hemisphereWidget_ == nullptr)
        return;
    SetButtonAccent(this->threeDButton_, enabled);
    this->hemisphereWidget_->setThreeDEnabled(enabled);
    this->threeDButton_->setToolTip(
        enabled ? I18N("关闭三维半球, 返回二维扫描视图.")
                : I18N("开启三维半球; 左键拖动旋转, 右键拖动平移, 滚轮缩放, 双击复位."));
    if (this->scanHintLabel_ != nullptr)
    {
        this->scanHintLabel_->setText(
            enabled ? I18N("三维半球: 左键拖动旋转, 右键或中键拖动平移, 滚轮缩放, 双击复位.")
                    : I18N("鼠标悬停查看 alt/az/SPL 或声压; 双击可将位置填入波束指向. "
                           "推理结果可通过工具栏的“推理”开关显示."));
    }
    QSettings().setValue(QStringLiteral("scan/threeD"), enabled);
}

void beamedge::client::MainWindow::retranslateDynamicUi()
{
    if (this->scanRateLabel_ != nullptr && !this->connected_)
        this->scanRateLabel_->setText(I18N("扫描帧率: -"));
    if (!this->connected_)
    {
        this->updateConnectionStatus(I18N("未连接"));
    }
    else if (!this->identityConfirmed_)
    {
        this->updateConnectionStatus(I18N("已连接"));
        this->serverInfoLabel_->clear();
    }
    else
    {
        this->updateConnectionStatus(I18N("已连接"));
        this->serverInfoLabel_->setText(
            I18N("服务器: %1")
                .arg(this->serverVersion_.isEmpty() ? I18N("未知") : this->serverVersion_));
    }
    this->updateBeamformerTooltip();
    this->updateHardwareFsUi();

    this->updateConnectionButtons();
    this->updateScanControlsUi();
    this->updateRecordingUi();
    this->updateScanRecordingUi();
    this->updateThreeDView(this->threeDButton_->isChecked());
    this->updateApplyFeedback();
    this->updateSaveStatusUi();
    this->updateStatusLabels();
    this->updatePlaybackUi();
    this->updateScanPlaybackUi();
    if (this->serverReady())
        this->applyServerLimits();
    if (this->spectrumTabs_ != nullptr)
    {
        this->spectrumTabs_->setTabToolTip(
            1, I18N("STFT 使用当前波形窗口数据, 不受重采样影响."));
    }
    this->waveformWidget_->update();
    this->spectrumWidget_->update();
    if (this->stftWidget_ != nullptr)
        this->stftWidget_->update();
    this->hemisphereWidget_->update();
    this->inferenceBarWidget_->update();
}

void beamedge::client::MainWindow::updateRunButton()
{
    if (this->startButton_ == nullptr)
        return;
    // Scan recording does not depend on the main beamformer state, so only an
    // active BF recording blocks stopping the beamformer.
    const bool bf_recording_locked = this->recordingUi_;
    if (this->deviceRunning_)
    {
        this->startButton_->setText(I18N("停止"));
        this->startButton_->setToolTip(
            bf_recording_locked
                ? I18N("录制中不可停止或重启波束形成器, 请先停止录制.")
                : I18N("停止波束形成"));
        SetButtonIcon(this->startButton_, QStringLiteral("stop"), kIconIdle);
    }
    else
    {
        this->startButton_->setText(I18N("启动"));
        this->startButton_->setToolTip(I18N("启动波束形成"));
        SetButtonIcon(this->startButton_, QStringLiteral("play"), kIconIdle);
    }
    this->startButton_->setEnabled(
        this->serverReady() && !this->runCommandPending_ &&
        !(bf_recording_locked && this->deviceRunning_));
}

void beamedge::client::MainWindow::updateBeamformerTooltip()
{
    if (this->beamformerCombo_ == nullptr)
        return;
    QString tooltip =
        I18N("当前波束算法: %1 (协议值 %2). 可选 DCRCB, MVDR, CBF, No BF; "
             "No BF 跳过波束求解并直通输出所选旁路通道的原始采样.")
            .arg(this->beamformerCombo_->currentText(),
                 this->beamformerCombo_->currentData().toString());
    if (this->recordingUi_ || this->scanRecordingUi_)
        tooltip += QStringLiteral("\n") + I18N("录制中不可切换波束形成器, 请先停止录制.");
    this->beamformerCombo_->setToolTip(tooltip);
}

void beamedge::client::MainWindow::updateNoBfChannelDisplay()
{
    if (this->beamformerCombo_ == nullptr)
        return;
    const int index = this->beamformerCombo_->findData(QStringLiteral("no_bf"));
    if (index < 0)
        return;
    const QString text = this->appliedNoBfChannel_.isEmpty()
                             ? QStringLiteral("No BF")
                             : QStringLiteral("No BF (%1)").arg(this->appliedNoBfChannel_);
    if (this->beamformerCombo_->itemText(index) != text)
    {
        const QSignalBlocker blocker(this->beamformerCombo_);
        this->beamformerCombo_->setItemText(index, text);
    }
    this->updateBeamformerTooltip();
}

QString beamedge::client::MainWindow::activeBeamformerKey() const
{
    const QString reported = CanonicalBeamformerKey(this->beamformerName_);
    if (!reported.isEmpty())
        return reported;
    if (this->appliedBeamformerValid_)
    {
        const QString applied = CanonicalBeamformerKey(this->appliedBeamformer_);
        if (!applied.isEmpty())
            return applied;
    }
    if (this->beamformerCombo_ != nullptr)
        return CanonicalBeamformerKey(this->beamformerCombo_->currentData().toString());
    return QString();
}

QString beamedge::client::MainWindow::activeNoBfChannel() const
{
    if (this->activeBeamformerKey() != QStringLiteral("no_bf"))
        return QString();
    if (!this->appliedNoBfChannel_.isEmpty())
        return this->appliedNoBfChannel_;
    if (!this->noBfChannel_.isEmpty())
        return this->noBfChannel_;
    return QStringLiteral("A1");
}

void beamedge::client::MainWindow::updateApplyFeedback()
{
    if (this->applyParametersButton_ == nullptr || this->fsSpin_ == nullptr ||
        this->beamformerCombo_ == nullptr || this->altSpin_ == nullptr ||
        this->azSpin_ == nullptr)
        return;

    AlgorithmValues current = this->algorithmValues_;
    current.samplingFrequency = this->fsSpin_->value();
    const bool algorithm_applied =
        this->appliedAlgorithmValid_ && !this->applyParametersPending_ &&
        SameValue(current.samplingFrequency, this->appliedAlgorithmValues_.samplingFrequency) &&
        SameValue(current.waveVelocity, this->appliedAlgorithmValues_.waveVelocity) &&
        SameValue(current.lowerFrequency, this->appliedAlgorithmValues_.lowerFrequency) &&
        SameValue(current.upperFrequency, this->appliedAlgorithmValues_.upperFrequency) &&
        SameValue(current.snapshotWindow, this->appliedAlgorithmValues_.snapshotWindow) &&
        SameValue(current.covarianceAverage, this->appliedAlgorithmValues_.covarianceAverage);
    const bool recording_locked = this->recordingUi_ || this->scanRecordingUi_;
    const bool beamformer_locked = recording_locked;
    const QString selected_beamformer = this->beamformerCombo_->currentData().toString();
    const bool beamformer_applied =
        this->appliedBeamformerValid_ && !this->applyBeamformerPending_ &&
        selected_beamformer == this->appliedBeamformer_ &&
        (selected_beamformer != QStringLiteral("no_bf") ||
         this->noBfChannel_ == this->appliedNoBfChannel_);
    const bool redirect_applied =
        this->appliedRedirectValid_ && !this->applyRedirectPending_ &&
        SameValue(this->altSpin_->value(), this->appliedAltDeg_) &&
        SameValue(this->azSpin_->value(), this->appliedAzDeg_);

    SetApplyButtonState(this->applyParametersButton_, I18N("应用"), I18N("应用中..."),
                        this->applyParametersPending_, algorithm_applied);
    SetApplyButtonState(this->applyBeamformerButton_, I18N("应用算法"), I18N("应用算法中..."),
                        this->applyBeamformerPending_, beamformer_applied);
    SetApplyButtonState(this->applyRedirectButton_, I18N("应用指向"), I18N("应用指向中..."),
                        this->applyRedirectPending_, redirect_applied);

    this->fsSpin_->setEnabled(this->serverReady() && !recording_locked);
    this->applyParametersButton_->setEnabled(
        this->serverReady() && !this->applyParametersPending_ && !recording_locked);
    this->beamformerCombo_->setEnabled(this->serverReady() && !beamformer_locked);
    this->applyBeamformerButton_->setEnabled(
        this->serverReady() && !this->applyBeamformerPending_ && !beamformer_locked);
    this->applyRedirectButton_->setEnabled(this->serverReady() && !this->applyRedirectPending_);
    this->resetButton_->setEnabled(this->serverReady() && !recording_locked);

    this->applyParametersButton_->setToolTip(
        recording_locked
            ? I18N("录制中不可修改采样率或算法参数, 请先停止录制.")
            : (algorithm_applied
                   ? I18N("当前采样率和算法参数已成功下发给服务器; 修改参数后需要重新应用.")
                   : (this->applyParametersPending_
                          ? I18N("正在等待服务端确认参数下发...")
                          : I18N("把当前采样率和设置中的其他算法参数下发到服务器."))));
    this->resetButton_->setToolTip(
        recording_locked
            ? I18N("录制中不可停止或重启波束形成器, 请先停止录制.")
            : I18N("按当前内存配置停止并重启波束形成器; 不重新读取配置文件和模型."));
    this->applyBeamformerButton_->setToolTip(
        beamformer_locked
            ? I18N("录制中不可切换波束形成器, 请先停止录制.")
            : (beamformer_applied
                   ? I18N("当前波束算法已成功下发给服务器; 切换算法后需要重新应用.")
                   : (this->applyBeamformerPending_
                          ? I18N("正在等待服务端确认算法切换...")
                          : I18N("把当前波束算法下发到服务器."))));
    this->updateBeamformerTooltip();
    this->applyRedirectButton_->setToolTip(
        redirect_applied
            ? I18N("当前指向已成功下发给服务器; 修改指向后需要重新应用.")
            : (this->applyRedirectPending_
                   ? I18N("正在等待服务端确认指向...")
                   : I18N("把当前指向 alt/az 下发到服务器.")));
}

void beamedge::client::MainWindow::updateHardwareFsUi()
{
    const bool valid = this->hardwareSamplingFrequency_ > 0.0 &&
                       this->hardwareConfiguredFrequency_ > 0.0;
    const QString text = valid
                             ? I18N("实际硬件分频: %1 Hz").arg(this->hardwareSamplingFrequency_, 0, 'f', 3)
                             : I18N("实际硬件分频: -");
    const QString tooltip =
        valid ? I18N("服务端 hardware_fs 返回的真实采样率: %1 Hz (配置 fs=%2 Hz)")
                    .arg(this->hardwareSamplingFrequency_, 0, 'f', 3)
                    .arg(this->hardwareConfiguredFrequency_, 0, 'f', 1)
              : I18N("等待服务端返回 hardware_fs 实际采样率.");
    if (this->fsActualLabel_ != nullptr)
    {
        this->fsActualLabel_->setText(text);
        this->fsActualLabel_->setToolTip(tooltip);
    }
    if (this->settingsDialog_ != nullptr)
        this->settingsDialog_->setHardwareSamplingFrequency(
            this->hardwareSamplingFrequency_, this->hardwareConfiguredFrequency_);
}

void beamedge::client::MainWindow::updateLeftPanelsForTab(int index)
{
    if (this->beamControlPanel_ != nullptr)
        this->beamControlPanel_->setVisible(index == 0);
    if (this->scanControlPanel_ != nullptr)
        this->scanControlPanel_->setVisible(index == 1);
}

void beamedge::client::MainWindow::scheduleMutualExclusion(int index)
{
    if (this->mutualExclusionTimer_ != nullptr)
        this->mutualExclusionTimer_->stop();
    if (!this->config_.mutualExclusion)
    {
        this->mutualExclusionStableTab_ = index;
        return;
    }
    if (index == this->mutualExclusionStableTab_)
        return;
    if (this->mutualExclusionTimer_ != nullptr)
        this->mutualExclusionTimer_->start();
}

void beamedge::client::MainWindow::syncMutualExclusionMemory()
{
    if (this->mutualExclusionMemoryInitialized_)
        return;
    this->mutualExclusionBfOn_ = this->deviceRunning_;
    this->mutualExclusionScanOn_ = this->scanEnabled_;
    this->mutualExclusionMemoryInitialized_ = true;
}

void beamedge::client::MainWindow::applyMutualExclusionForTab(int index)
{
    if (!this->config_.mutualExclusion || this->tabs_ == nullptr ||
        this->tabs_->currentIndex() != index)
        return;
    if (index == this->mutualExclusionStableTab_)
        return;
    this->mutualExclusionStableTab_ = index;
    if (!this->serverReady() || this->playbackActive_ || this->scanPlaybackActive_)
        return;
    this->syncMutualExclusionMemory();
    if (index == 0)
    {
        if (this->scanEnabled_ || this->mutualExclusionScanOn_)
        {
            if (this->scanRecordingUi_)
            {
                this->logMessage(QStringLiteral(
                    "Mutual exclusion: skipping scan disable while scan recording"));
            }
            else
            {
                this->logMessage(QStringLiteral(
                    "Mutual exclusion: switching to Output waveform, disabling spatial scan"));
                this->statusBar()->showMessage(I18N("互斥控制: 正在关闭空间扫描"), 4000);
                this->sendCommand(QStringLiteral("disable_scan"));
            }
        }
        if (this->mutualExclusionBfOn_ && !this->deviceRunning_)
        {
            if (this->recordingUi_)
            {
                this->logMessage(QStringLiteral(
                    "Mutual exclusion: skipping beamformer start while BF recording"));
            }
            else if (this->runCommandPending_)
            {
                this->logMessage(QStringLiteral(
                    "Mutual exclusion: skipping beamformer start, command pending"));
            }
            else
            {
                this->logMessage(QStringLiteral(
                    "Mutual exclusion: switching to Output waveform, starting beamformer"));
                this->statusBar()->showMessage(I18N("互斥控制: 正在开启波束形成器"), 4000);
                this->onStart();
            }
        }
    }
    else if (index == 1)
    {
        if (this->deviceRunning_)
        {
            if (this->recordingUi_)
            {
                this->logMessage(QStringLiteral(
                    "Mutual exclusion: skipping beamformer stop while BF recording"));
            }
            else
            {
                this->logMessage(QStringLiteral(
                    "Mutual exclusion: switching to Spatial scan, stopping beamformer"));
                this->statusBar()->showMessage(I18N("互斥控制: 正在停止波束形成器"), 4000);
                this->onStop();
            }
        }
        if (this->mutualExclusionScanOn_ && !this->scanEnabled_)
        {
            this->logMessage(QStringLiteral(
                "Mutual exclusion: switching to Spatial scan, enabling spatial scan"));
            this->statusBar()->showMessage(I18N("互斥控制: 正在开启空间扫描"), 4000);
            this->sendChangeScanTaperCommand(QStringLiteral("mutual exclusion"));
            this->sendEnableScanCommand(QStringLiteral("mutual exclusion"));
        }
    }
}

void beamedge::client::MainWindow::updateSaveStatusUi()
{
    QStringList parts;
    if (this->recordingFinalizing_ && this->recorder_)
    {
        const quint64 total = this->recordingFinalizeFrames_;
        quint64 written = this->recorder_->framesWritten();
        if (total > 0 && written > total)
            written = total;
        const int percent = total == 0
                                ? 100
                                : static_cast<int>(written * 100 / total);
        parts << I18N("BF 波形 %1/%2 帧 (%3%)")
                     .arg(written)
                     .arg(total)
                     .arg(percent);
    }
    if (this->scanRecordingFinalizing_ && this->scanRecorder_)
    {
        const quint64 total = this->scanRecordingFinalizeFrames_;
        quint64 written = this->scanRecorder_->framesWritten();
        if (total > 0 && written > total)
            written = total;
        const int percent = total == 0
                                ? 100
                                : static_cast<int>(written * 100 / total);
        parts << I18N("扫描 %1/%2 帧 (%3%)")
                     .arg(written)
                     .arg(total)
                     .arg(percent);
    }
    if (this->saveStatusLabel_ != nullptr)
    {
        this->saveStatusLabel_->setText(
            parts.isEmpty() ? I18N("后台保存: 无")
                            : I18N("后台保存: ") +
                                  parts.join(QStringLiteral(" | ")));
    }
    if (!parts.isEmpty())
    {
        this->statusBar()->showMessage(
            I18N("正在后台保存录制: ") + parts.join(QStringLiteral(" | ")));
    }
}

void beamedge::client::MainWindow::stopRecording(const QString &reason, bool notify)
{
    if (this->recordingFinalizing_)
    {
        this->recordingFinalizeNotify_ = this->recordingFinalizeNotify_ || notify;
        return;
    }
    if (!this->recordingUi_ && !this->recorder_->isActive())
        return;

    const QString path = this->currentRecordingPath_;
    this->recorder_->requestStop();
    this->recordingFinalizeFrames_ = this->recorder_->finalizeFrames();
    this->recordingFinalizing_ = true;
    this->recordingFinalizeNotify_ = notify;
    this->recordingFinalizePath_ = path;
    this->currentRecordingPath_.clear();
    this->recordingUi_ = false;
    this->recordingBeamformer_.clear();
    this->recordingBeamformerChannel_.clear();
    this->logMessage(LOG("Stopping recording (%1): saving in background, frames=%2")
                         .arg(reason)
                         .arg(this->recorder_->framesWritten()));
    this->updateRecordingUi();
    this->updateSaveStatusUi();
}

void beamedge::client::MainWindow::maybeFinishRecording()
{
    if (this->recordingFinalizing_)
    {
        if (this->recorder_->isRunning())
            return;

        const QString error = this->recorder_->lastError();
        const QString path = this->recordingFinalizePath_;
        const bool notify = this->recordingFinalizeNotify_;
        this->recordingFinalizing_ = false;
        this->recordingFinalizeNotify_ = false;
        this->recordingFinalizePath_.clear();
        this->recordingFinalizeFrames_ = 0;

        this->logMessage(LOG("Recording saved: frames=%1, data=%2 MB, dropped=%3")
                             .arg(this->recorder_->framesWritten())
                             .arg(this->recorder_->payloadBytes() / (1024.0 * 1024.0), 0, 'f', 2)
                             .arg(this->recorder_->droppedFrames()));
        if (error.isEmpty())
        {
            this->lastRecordingPath_ = path;
            if (!path.isEmpty())
            {
                this->logMessage(LOG("Recording file saved: ") + path);
                this->addRecentRecording(path);
                this->statusBar()->showMessage(
                    I18N("录制已保存: %1(%2 帧)")
                        .arg(QDir::toNativeSeparators(path))
                        .arg(this->recorder_->framesWritten()),
                    8000);
            }
        }
        else
        {
            this->lastRecordingPath_.clear();
            this->logMessage(LOG("Recording error: ") + error);
            this->statusBar()->showMessage(I18N("录制保存失败: ") + error, 8000);
            if (notify)
                QMessageBox::warning(this, I18N("录制失败"), error);
        }
        this->updateRecordingUi();
        this->updateSaveStatusUi();
        return;
    }

    if (this->recordingUi_ && !this->recorder_->isActive())
    {
        const QString error = this->recorder_->lastError();
        if (error.isEmpty())
            this->lastRecordingPath_ = this->currentRecordingPath_;
        else
            this->lastRecordingPath_.clear();
        this->currentRecordingPath_.clear();
        this->recordingUi_ = false;
        this->logMessage(LOG("Recording thread finished") + (error.isEmpty() ? QString() : QStringLiteral(": ") + error));
        this->updateRecordingUi();
    }
}

void beamedge::client::MainWindow::onScanRecordClicked()
{
    if (this->scanRecordingFinalizing_)
    {
        this->logMessage(LOG("The scan recording file is still saving; please wait"));
        return;
    }
    if (this->scanRecordingUi_)
    {
        this->stopScanRecording(QStringLiteral("user stopped"), true);
        return;
    }
    if (!this->serverReady())
    {
        this->logMessage(LOG("Server identity not confirmed; cannot record scan"));
        return;
    }

    const QString directory = this->recordingDirectoryPath();
    if (!QDir().mkpath(directory))
    {
        const QString message = I18N("无法创建录制目录: ") + directory;
        this->logMessage(LOG("Cannot create recording directory: ") + directory);
        QMessageBox::warning(this, I18N("扫描录制"), message);
        return;
    }
    if (this->config_.recordingDirectory != directory)
    {
        this->config_.recordingDirectory = directory;
        QString config_error;
        if (!saveAppConfig(this->config_, &config_error))
            this->logMessage(LOG("Failed to save recording directory: ") + config_error);
    }
    if (!this->hasRecordingDiskSpace(128LL * 1024 * 1024, true))
        return;

    const int index = nextScanRecordingIndex(directory, this->taskId_, this->nextScanRecordingIndex_);
    const QString path = scanRecordingFilePath(directory, this->taskId_, index);
    const QString beamformer = this->activeBeamformerKey();
    const QString beamformer_channel = this->activeNoBfChannel();
    if (!beamformer.isEmpty() && this->beamformerCombo_ != nullptr)
    {
        const int combo_index = this->beamformerCombo_->findData(beamformer);
        if (combo_index >= 0 && combo_index != this->beamformerCombo_->currentIndex())
        {
            const QSignalBlocker blocker(this->beamformerCombo_);
            this->beamformerCombo_->setCurrentIndex(combo_index);
        }
    }
    this->scanRecordingBeamformer_ = beamformer;
    this->scanRecordingBeamformerChannel_ = beamformer_channel;
    const QJsonObject metadata = this->scanRecordingMetadata(index);
    if (!this->scanRecorder_->start(path, metadata, 0))
    {
        this->scanRecordingBeamformer_.clear();
        this->scanRecordingBeamformerChannel_.clear();
        const QString message = I18N("扫描录制启动失败: ") + this->scanRecorder_->lastError();
        this->logMessage(LOG("Failed to start scan recording: ") + this->scanRecorder_->lastError());
        QMessageBox::warning(this, I18N("扫描录制"), message);
        return;
    }

    this->nextScanRecordingIndex_ = index + 1;
    this->scanCurrentRecordingPath_ = path;
    this->scanLastRecordingPath_.clear();
    this->scanRecordingUi_ = true;
    this->scanRecordingFinalizing_ = false;
    this->scanRecordingFinalizeFrames_ = 0;
    this->scanRecordingStartedMs_ = QDateTime::currentMSecsSinceEpoch();
    this->logMessage(LOG("Started scan SPL recording: %1 (task%2, scan%3, beamformer=%4)")
                         .arg(path, this->taskId_)
                         .arg(index)
                         .arg(I18n::englishText(BeamformerDisplayText(beamformer, beamformer_channel))));
    if (!this->scanEnabled_)
        this->logMessage(LOG("Scan is not enabled; recording will wait for scan data"));
    this->updateScanRecordingUi();
}

QJsonObject beamedge::client::MainWindow::scanRecordingMetadata(int index) const
{
    QJsonObject metadata;
    metadata["protocol_version"] = 1;
    metadata["client_version"] = QCoreApplication::applicationVersion();
    metadata["sample_format"] = QStringLiteral("int32_millidb");
    metadata["data_mode"] = QStringLiteral("spl_db");
    const QString server = QStringLiteral("%1:%2")
                               .arg(this->currentHost_.isEmpty() ? this->config_.host : this->currentHost_)
                               .arg(this->currentPort_ == 0 ? this->config_.port : this->currentPort_);
    metadata["server"] = server;
    metadata["start_utc"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    metadata["task_id"] = this->taskId_;
    metadata["recording_index"] = index;
    metadata["points_half"] = this->config_.scanPointsHalf;
    metadata["alt_min_deg"] = this->config_.scanAltMinDeg;
    metadata["scan_algorithm"] = this->config_.scanAlgorithm;
    metadata["scan_weighting"] = this->config_.scanWeighting;
    metadata["sample_rate_millihz"] =
        static_cast<qint64>(std::llround(this->currentSampleRateHz() * 1000.0));
    metadata["lower_frequency"] = this->algorithmValues_.lowerFrequency;
    metadata["upper_frequency"] = this->algorithmValues_.upperFrequency;
    const QString beamformer = CanonicalBeamformerKey(this->scanRecordingBeamformer_);
    if (!beamformer.isEmpty())
    {
        metadata["beamformer"] = beamformer;
        if (beamformer == QStringLiteral("no_bf") &&
            !this->scanRecordingBeamformerChannel_.isEmpty())
        {
            metadata["no_bf_channel"] = this->scanRecordingBeamformerChannel_;
        }
    }
    if (this->sensitivityValid_)
        metadata["sensitivity_at_1khz_db"] = this->sensitivityAt1kHzDb_;
    if (this->opAmpGainValid_)
        metadata["op_amp_gain"] = this->opAmpGain_;
    return metadata;
}

void beamedge::client::MainWindow::updateScanRecordingUi()
{
    this->scanRecordButton_->setText(this->scanRecordingFinalizing_
                                         ? I18N("保存中...")
                                         : (this->scanRecordingUi_ ? I18N("停止录制")
                                                                   : I18N("开始录制")));
    SetButtonAccent(this->scanRecordButton_, true);
    SetButtonIcon(this->scanRecordButton_, QStringLiteral("record"),
                  this->scanRecordingUi_ ? kIconRecording : kIconOnAccent);
    this->scanRecordButton_->setEnabled(this->serverReady() &&
                                        !this->scanRecordingFinalizing_);
    if (this->scanRecordAction_ != nullptr)
        this->scanRecordAction_->setEnabled(this->scanRecordButton_->isEnabled());
    if (this->recordingUi_ || this->scanRecordingUi_)
    {
        if (!this->recordPulseTimer_->isActive())
            this->recordPulseTimer_->start();
    }
    else
    {
        this->recordPulseTimer_->stop();
        this->scanRecordButton_->setStyleSheet(QString());
        if (this->recordButton_ != nullptr)
            this->recordButton_->setStyleSheet(QString());
    }
    this->updateApplyFeedback();
    this->updateConnectionButtons();
    this->updateRunButton();
}

void beamedge::client::MainWindow::stopScanRecording(const QString &reason, bool notify)
{
    if (this->scanRecordingFinalizing_)
    {
        this->scanRecordingFinalizeNotify_ =
            this->scanRecordingFinalizeNotify_ || notify;
        return;
    }
    if (!this->scanRecordingUi_ && !this->scanRecorder_->isActive())
        return;
    const QString path = this->scanCurrentRecordingPath_;
    this->scanRecorder_->requestStop();
    this->scanRecordingFinalizeFrames_ = this->scanRecorder_->finalizeFrames();
    this->scanRecordingFinalizing_ = true;
    this->scanRecordingFinalizeNotify_ = notify;
    this->scanRecordingFinalizePath_ = path;
    this->scanCurrentRecordingPath_.clear();
    this->scanRecordingUi_ = false;
    this->scanRecordingBeamformer_.clear();
    this->scanRecordingBeamformerChannel_.clear();
    this->logMessage(LOG("Stopping scan recording (%1): saving in background, frames=%2")
                         .arg(reason)
                         .arg(this->scanRecorder_->framesWritten()));
    this->updateScanRecordingUi();
    this->updateSaveStatusUi();
}

void beamedge::client::MainWindow::maybeFinishScanRecording()
{
    if (this->scanRecordingFinalizing_)
    {
        if (this->scanRecorder_->isRunning())
            return;

        const QString error = this->scanRecorder_->lastError();
        const QString path = this->scanRecordingFinalizePath_;
        const bool notify = this->scanRecordingFinalizeNotify_;
        this->scanRecordingFinalizing_ = false;
        this->scanRecordingFinalizeNotify_ = false;
        this->scanRecordingFinalizePath_.clear();
        this->scanRecordingFinalizeFrames_ = 0;

        this->logMessage(LOG("Scan recording saved: frames=%1, data=%2 KB, dropped=%3")
                             .arg(this->scanRecorder_->framesWritten())
                             .arg(this->scanRecorder_->payloadBytes() / 1024.0, 0, 'f', 1)
                             .arg(this->scanRecorder_->droppedFrames()));
        if (error.isEmpty())
        {
            this->scanLastRecordingPath_ = path;
            if (!path.isEmpty())
            {
                this->logMessage(LOG("Scan recording file saved: ") + path);
                this->addRecentRecording(path);
                this->statusBar()->showMessage(
                    I18N("扫描录制已保存: %1(%2 帧)")
                        .arg(QDir::toNativeSeparators(path))
                        .arg(this->scanRecorder_->framesWritten()),
                    8000);
            }
        }
        else
        {
            this->scanLastRecordingPath_.clear();
            this->logMessage(LOG("Scan recording error: ") + error);
            this->statusBar()->showMessage(I18N("扫描录制保存失败: ") + error, 8000);
            if (notify)
                QMessageBox::warning(this, I18N("扫描录制失败"), error);
        }
        this->updateScanRecordingUi();
        this->updateSaveStatusUi();
        return;
    }

    if (this->scanRecordingUi_ && !this->scanRecorder_->isActive())
    {
        const QString error = this->scanRecorder_->lastError();
        if (error.isEmpty())
            this->scanLastRecordingPath_ = this->scanCurrentRecordingPath_;
        else
            this->scanLastRecordingPath_.clear();
        this->scanCurrentRecordingPath_.clear();
        this->scanRecordingUi_ = false;
        this->logMessage(LOG("Scan recording thread finished") +
                         (error.isEmpty() ? QString() : QStringLiteral(": ") + error));
        this->updateScanRecordingUi();
    }
}

double beamedge::client::MainWindow::liveSampleRateForConfigured(double configuredFs) const
{
    if (this->hardwareSamplingFrequency_ > 0.0 &&
        this->hardwareConfiguredFrequency_ > 0.0 &&
        SameValue(configuredFs, this->hardwareConfiguredFrequency_))
        return this->hardwareSamplingFrequency_;
    return configuredFs;
}

double beamedge::client::MainWindow::currentSampleRateHz() const
{
    const double configured = this->algorithmValues_.samplingFrequency;
    if (this->hardwareSamplingFrequency_ > 0.0 &&
        this->hardwareConfiguredFrequency_ > 0.0 &&
        SameValue(configured, this->hardwareConfiguredFrequency_))
        return this->hardwareSamplingFrequency_;
    if (this->waveformBuffer_.sampleRateHz() > 0.0)
        return this->waveformBuffer_.sampleRateHz();
    return configured;
}

QJsonObject beamedge::client::MainWindow::algorithmParameters(const AlgorithmValues &values) const
{
    QJsonObject params;
    params["fs"] = this->numberString(values.samplingFrequency);
    params["wave_velocity"] = this->numberString(values.waveVelocity);
    params["lower_frequency"] = this->numberString(values.lowerFrequency);
    params["upper_frequency"] = this->numberString(values.upperFrequency);
    params["snapshot_window_size"] = this->numberString(values.snapshotWindow);
    params["covariance_average_index"] = this->numberString(values.covarianceAverage);
    return params;
}

bool beamedge::client::MainWindow::validateAlgorithmValues(const AlgorithmValues &values,
                                                         QString *error,
                                                         QString *englishError) const
{
    const auto fail = [error, englishError](const QString &message,
                                            const QString &englishMessage)
    {
        if (error != nullptr)
            *error = message;
        if (englishError != nullptr)
            *englishError = englishMessage;
        return false;
    };
    if (!(values.samplingFrequency >= this->serverLimits_.minSamplingFrequencyHz) ||
        !(values.samplingFrequency <= this->serverLimits_.maxSamplingFrequencyHz))
    {
        return fail(I18N("fs 超出服务端范围 %1..%2 Hz")
                        .arg(this->serverLimits_.minSamplingFrequencyHz)
                        .arg(this->serverLimits_.maxSamplingFrequencyHz),
                    LOG("fs out of server range %1..%2 Hz")
                        .arg(this->serverLimits_.minSamplingFrequencyHz)
                        .arg(this->serverLimits_.maxSamplingFrequencyHz));
    }
    if (!(values.lowerFrequency >= this->serverLimits_.minFrequencyHz) ||
        !(values.upperFrequency >= this->serverLimits_.minFrequencyHz) ||
        values.lowerFrequency >= values.upperFrequency ||
        values.upperFrequency >= values.samplingFrequency / 2.0)
    {
        return fail(I18N("需要 %1 <= lower < upper < fs/2")
                        .arg(this->serverLimits_.minFrequencyHz),
                    LOG("requires %1 <= lower < upper < fs/2")
                        .arg(this->serverLimits_.minFrequencyHz));
    }
    if (values.waveVelocity <= 0.0 || values.snapshotWindow < 1.0 ||
        values.covarianceAverage < 0.0 || values.covarianceAverage >= 1.0)
    {
        return fail(I18N("声速/快照窗口/协方差系数无效"),
                    LOG("invalid wave velocity, snapshot window, or covariance"));
    }
    if (error != nullptr)
        error->clear();
    if (englishError != nullptr)
        englishError->clear();
    return true;
}

QJsonObject beamedge::client::MainWindow::recordingMetadata(int index) const
{
    QJsonObject metadata;
    metadata["protocol_version"] = 1;
    metadata["client_version"] = QCoreApplication::applicationVersion();
    const int bits = this->config_.recordingBitDepth == 32 ? 32 : 16;
    metadata["sample_rate_millihz"] = static_cast<qint64>(std::llround(this->currentSampleRateHz() * 1000.0));
    metadata["bits_per_sample"] = bits;
    metadata["sample_format"] = bits == 16 ? QStringLiteral("int16_symmetric")
                                           : QStringLiteral("int32_q16.16");
    const QString server = QStringLiteral("%1:%2")
                               .arg(this->currentHost_.isEmpty() ? this->config_.host : this->currentHost_)
                               .arg(this->currentPort_ == 0 ? this->config_.port : this->currentPort_);
    metadata["server"] = server;
    metadata["start_utc"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    metadata["task_id"] = this->taskId_;
    metadata["recording_index"] = index;
    const QString beamformer = CanonicalBeamformerKey(this->recordingBeamformer_);
    if (!beamformer.isEmpty())
    {
        metadata["beamformer"] = beamformer;
        if (beamformer == QStringLiteral("no_bf") &&
            !this->recordingBeamformerChannel_.isEmpty())
        {
            metadata["no_bf_channel"] = this->recordingBeamformerChannel_;
        }
    }
    metadata["op_amp_gain"] =
        (this->opAmpGainValid_ && this->opAmpGain_ > 0.0) ? this->opAmpGain_ : 1.0;
    metadata["sensitivity_at_1khz_db"] =
        this->sensitivityValid_ ? this->sensitivityAt1kHzDb_ : 0.0;
    metadata["target_alt_deg"] = this->altSpin_->value();
    metadata["target_az_deg"] = this->azSpin_->value();
    metadata["algorithm"] = this->algorithmParameters(this->algorithmValues_);
    return metadata;
}

QString beamedge::client::MainWindow::recordingDirectoryPath() const
{
    QString directory = this->config_.recordingDirectory.trimmed();
    if (directory.isEmpty())
        directory = defaultRecordingDirectory();
    if (QDir::isRelativePath(directory))
    {
        QString base = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        if (base.isEmpty())
            base = QCoreApplication::applicationDirPath();
        directory = QDir(base).filePath(directory);
    }
    return QDir::cleanPath(QDir(directory).absolutePath());
}


QString beamedge::client::MainWindow::numberString(double value) const
{
    return QString::number(value, 'f', 6);
}

beamedge::client::AlgorithmValues beamedge::client::MainWindow::configAlgorithmValues() const
{
    AlgorithmValues values;
    values.samplingFrequency = this->config_.algorithmSamplingFrequency;
    values.waveVelocity = this->config_.algorithmWaveVelocity;
    values.lowerFrequency = this->config_.algorithmLowerFrequency;
    values.upperFrequency = this->config_.algorithmUpperFrequency;
    values.snapshotWindow = this->config_.algorithmSnapshotWindow;
    values.covarianceAverage = this->config_.algorithmCovarianceAverage;
    return values;
}

void beamedge::client::MainWindow::setConfigAlgorithmValues(const AlgorithmValues &values)
{
    this->config_.algorithmSamplingFrequency = values.samplingFrequency;
    this->config_.algorithmWaveVelocity = values.waveVelocity;
    this->config_.algorithmLowerFrequency = values.lowerFrequency;
    this->config_.algorithmUpperFrequency = values.upperFrequency;
    this->config_.algorithmSnapshotWindow = values.snapshotWindow;
    this->config_.algorithmCovarianceAverage = values.covarianceAverage;
    this->config_.hasAlgorithmSettings = true;
}

bool beamedge::client::MainWindow::saveConfigWithErrorLog(const QString &context)
{
    QString error;
    if (saveAppConfig(this->config_, &error))
        return true;
    this->logMessage(LOG("Failed to save configuration") + QStringLiteral("(") + context +
                     QStringLiteral("): ") + error);
    return false;
}

void beamedge::client::MainWindow::applyAlgorithmValuesToUi(const AlgorithmValues &values,
                                                            bool updateSettingsDialog)
{
    const AlgorithmValues previous = this->algorithmValues_;
    const bool changed =
        !SameValue(previous.samplingFrequency, values.samplingFrequency) ||
        !SameValue(previous.waveVelocity, values.waveVelocity) ||
        !SameValue(previous.lowerFrequency, values.lowerFrequency) ||
        !SameValue(previous.upperFrequency, values.upperFrequency) ||
        !SameValue(previous.snapshotWindow, values.snapshotWindow) ||
        !SameValue(previous.covarianceAverage, values.covarianceAverage);
    const double old_rate = this->waveformBuffer_.sampleRateHz();
    this->algorithmValues_ = values;
    if (values.samplingFrequency > 0.0)
    {
        const double buffer_rate =
            this->liveSampleRateForConfigured(values.samplingFrequency);
        this->waveformBuffer_.configure(buffer_rate, this->config_.historySeconds);
        if (old_rate <= 0.0 || std::abs(old_rate - buffer_rate) > 1e-6)
        {
            this->waveformWidget_->setViewWindowSeconds(this->windowSecondsSpin_->value());
            this->waveformWidget_->resetView();
            if (std::abs(buffer_rate - values.samplingFrequency) > 1e-6)
            {
                this->logMessage(LOG("Waveform buffer reinitialized at actual sample rate %1 Hz (configured fs=%2 Hz)")
                                     .arg(buffer_rate, 0, 'f', 3)
                                     .arg(values.samplingFrequency, 0, 'f', 3));
            }
            else
            {
                this->logMessage(LOG("Waveform buffer reinitialized for %1 Hz")
                                     .arg(buffer_rate, 0, 'f', 3));
            }
        }
        if (this->fsSpin_ != nullptr)
        {
            const QSignalBlocker blocker(this->fsSpin_);
            if (values.samplingFrequency < this->fsSpin_->minimum())
                this->fsSpin_->setMinimum(values.samplingFrequency);
            if (values.samplingFrequency > this->fsSpin_->maximum())
                this->fsSpin_->setMaximum(values.samplingFrequency);
            this->fsSpin_->setValue(values.samplingFrequency);
        }
    }
    if (updateSettingsDialog && changed && this->settingsDialog_ != nullptr)
        this->settingsDialog_->setAlgorithmValues(this->algorithmValues_);
    this->updateApplyFeedback();
}

void beamedge::client::MainWindow::applyAlgorithmParameters(const QJsonObject &params)
{
    const auto read_number_value = [&params](const QString &key, double *target) -> bool
    {
        const QJsonValue value = params.value(key);
        if (value.isDouble())
        {
            const double number = value.toDouble();
            if (std::isfinite(number))
            {
                *target = number;
                return true;
            }
            return false;
        }
        if (value.isString())
        {
            bool ok = false;
            const double number = value.toString().toDouble(&ok);
            if (ok && std::isfinite(number))
            {
                *target = number;
                return true;
            }
        }
        return false;
    };
    const auto read_double = [&read_number_value](const QString &key, double *target)
    {
        read_number_value(key, target);
    };
    double fs = this->algorithmValues_.samplingFrequency;
    double velocity = this->algorithmValues_.waveVelocity;
    double lower = this->algorithmValues_.lowerFrequency;
    double upper = this->algorithmValues_.upperFrequency;
    double snapshot = this->algorithmValues_.snapshotWindow;
    double covariance = this->algorithmValues_.covarianceAverage;
    read_double(QStringLiteral("fs"), &fs);
    read_double(QStringLiteral("wave_velocity"), &velocity);
    read_double(QStringLiteral("lower_frequency"), &lower);
    read_double(QStringLiteral("upper_frequency"), &upper);
    read_double(QStringLiteral("snapshot_window_size"), &snapshot);
    read_double(QStringLiteral("covariance_average_index"), &covariance);
    double sensitivity = 0.0;
    double op_amp_gain = 1.0;
    const bool sensitivity_valid =
        read_number_value(QStringLiteral("sensitivity-at-1kHz-dB"), &sensitivity);
    const bool op_amp_gain_valid =
        read_number_value(QStringLiteral("op-amp-gain"), &op_amp_gain) &&
        op_amp_gain > 0.0;
    this->sensitivityAt1kHzDb_ = sensitivity_valid ? sensitivity : 0.0;
    this->opAmpGain_ = op_amp_gain_valid ? op_amp_gain : 1.0;
    this->sensitivityValid_ = sensitivity_valid;
    this->opAmpGainValid_ = op_amp_gain_valid;

    double hardware_fs = 0.0;
    const bool hardware_fs_valid =
        read_number_value(QStringLiteral("hardware_fs"), &hardware_fs) &&
        hardware_fs > 0.0;
    AlgorithmValues server_values;
    server_values.samplingFrequency = fs > 0.0 ? fs : this->algorithmValues_.samplingFrequency;
    this->hardwareSamplingFrequency_ = hardware_fs_valid ? hardware_fs : 0.0;
    this->hardwareConfiguredFrequency_ =
        hardware_fs_valid ? server_values.samplingFrequency : 0.0;
    if (hardware_fs_valid)
    {
        this->logMessage(LOG("Server actual hardware sample rate: configured fs=%1 Hz, hardware_fs=%2 Hz")
                             .arg(server_values.samplingFrequency, 0, 'f', 1)
                             .arg(hardware_fs, 0, 'f', 3));
    }
    else
    {
        this->logMessage(LOG("Server did not return hardware_fs; using configured fs or frame sample rate"));
    }
    this->updateHardwareFsUi();
    server_values.waveVelocity = velocity;
    server_values.lowerFrequency = lower;
    server_values.upperFrequency = upper;
    server_values.snapshotWindow = snapshot;
    server_values.covarianceAverage = covariance;

    const auto values_differ = [](const AlgorithmValues &a, const AlgorithmValues &b)
    {
        return !SameValue(a.samplingFrequency, b.samplingFrequency) ||
               !SameValue(a.waveVelocity, b.waveVelocity) ||
               !SameValue(a.lowerFrequency, b.lowerFrequency) ||
               !SameValue(a.upperFrequency, b.upperFrequency) ||
               !SameValue(a.snapshotWindow, b.snapshotWindow) ||
               !SameValue(a.covarianceAverage, b.covarianceAverage);
    };

    const bool use_server_defaults =
        this->syncServerScanDefaults_ || !this->config_.hasAlgorithmSettings;
    if (use_server_defaults)
    {
        this->applyAlgorithmValuesToUi(server_values, true);
        this->setConfigAlgorithmValues(server_values);
        const bool saved = this->saveConfigWithErrorLog(LOG("server default algorithm parameters"));
        this->logMessage(LOG("Loaded %1 server default algorithm parameters: fs=%2 Hz, sound speed=%3 m/s, passband=%4..%5 Hz, snapshot window=%6, covariance average=%7")
                             .arg(saved ? LOG("and saved") : LOG("(save failed)"))
                             .arg(server_values.samplingFrequency, 0, 'f', 1)
                             .arg(server_values.waveVelocity, 0, 'f', 1)
                             .arg(server_values.lowerFrequency, 0, 'f', 1)
                             .arg(server_values.upperFrequency, 0, 'f', 1)
                             .arg(server_values.snapshotWindow, 0, 'f', 1)
                             .arg(server_values.covarianceAverage, 0, 'f', 2));
    }
    else
    {
        const AlgorithmValues saved_values = this->configAlgorithmValues();
        QString validation_error;
        QString english_validation_error;
        if (!this->validateAlgorithmValues(saved_values, &validation_error,
                                           &english_validation_error))
        {
            this->logMessage(LOG("Saved local algorithm parameters are invalid (%1); using server parameters")
                                 .arg(english_validation_error));
            this->applyAlgorithmValuesToUi(server_values, true);
            this->setConfigAlgorithmValues(server_values);
            this->saveConfigWithErrorLog(LOG("server algorithm parameters"));
        }
        else if (!this->algorithmSyncAttempted_ && values_differ(saved_values, server_values) &&
                 this->serverReady())
        {
            this->algorithmSyncAttempted_ = true;
            this->applyAlgorithmValuesToUi(saved_values, true);
            this->pendingAlgorithmValues_ = saved_values;
            this->applyParametersPending_ = true;
            this->updateApplyFeedback();
            this->sendCommand(QStringLiteral("change_algorithm_parameters"),
                              this->algorithmParameters(saved_values));
            this->logMessage(LOG("Saved local algorithm parameters differ from the server; restoring them to the server"));
        }
        else
        {
            this->applyAlgorithmValuesToUi(server_values, true);
            if (values_differ(this->configAlgorithmValues(), server_values))
            {
                this->setConfigAlgorithmValues(server_values);
                const bool saved = this->saveConfigWithErrorLog(LOG("sync server algorithm parameters"));
                if (saved)
                    this->logMessage(LOG("Synced server algorithm parameters to the local configuration"));
            }
        }
    }

    if (this->settingsDialog_ != nullptr)
    {
        this->settingsDialog_->setCalibrationValues(this->sensitivityAt1kHzDb_,
                                                    this->sensitivityValid_,
                                                    this->opAmpGain_,
                                                    this->opAmpGainValid_);
        this->settingsDialog_->setAlgorithmStatus(I18N("已读取服务端当前算法参数."));
    }
    this->updateHardwareFsUi();
    this->updateApplyFeedback();
}

void beamedge::client::MainWindow::applyInferenceMetadata(const QJsonObject &params)
{
    const QJsonValue length_value = params.value(QStringLiteral("inference_tensor_length"));
    int length = 0;
    bool length_ok = false;
    if (length_value.isString())
        length = length_value.toString().toInt(&length_ok);
    else if (length_value.isDouble())
    {
        length = length_value.toInt();
        length_ok = true;
    }
    if (length_ok)
    {
        length = std::max(0, length);
        if (length != this->inferenceTensorLength_)
        {
            this->inferenceTensorLength_ = length;
            this->latestInference_ = InferenceFrame();
            this->hasInference_ = false;
            this->lastInferenceSequence_ = -1;
            this->lastInferenceWarnLength_ = -1;
            if (this->inferenceBarWidget_ != nullptr)
            {
                this->inferenceBarWidget_->clear();
                this->inferenceBarWidget_->setExpectedLength(length);
            }
        }
    }

    const QString format = params.value(QStringLiteral("inference_format")).toString().trimmed().toLower();
    if (!format.isEmpty() && format != QStringLiteral("q31"))
        this->logMessage(LOG("Unsupported inference format: ") + format);
}

void beamedge::client::MainWindow::applyServerLimits()
{
    const ServerLimits &limits = this->serverLimits_;
    const double fs_min = std::max(0.001, limits.minSamplingFrequencyHz);
    const double fs_max = std::max(fs_min, limits.maxSamplingFrequencyHz);
    const double frequency_min = std::max(0.001, limits.minFrequencyHz);

    const double current_fs = this->algorithmValues_.samplingFrequency;
    if (current_fs < fs_min || current_fs > fs_max)
    {
        this->logMessage(LOG("Current fs=%1 Hz exceeds the server range %2..%3 Hz")
                             .arg(current_fs)
                             .arg(fs_min)
                             .arg(fs_max));
    }

    const QString limits_text =
        I18N("服务端限制: fs %1..%2 Hz, 频率 >= %3 Hz, FFT %4 点, FIR %5, "
                       "DMA %6 点, 最大扫描点 %7, 声速 <= %8 m/s")
            .arg(fs_min, 0, 'f', 1)
            .arg(fs_max, 0, 'f', 1)
            .arg(frequency_min, 0, 'f', 1)
            .arg(limits.fftPoints)
            .arg(limits.firLength)
            .arg(limits.dmaBufferPoints)
            .arg(limits.maxScanPoints)
            .arg(limits.maxWaveVelocity, 0, 'f', 0);
    this->serverInfoLabel_->setToolTip(limits_text);
    const double current_value = this->fsSpin_->value();
    this->fsSpin_->setRange(std::min(fs_min, current_value), std::max(fs_max, current_value));
    this->fsSpin_->setToolTip(limits_text + I18N(" 修改后点击 应用 下发."));
}
