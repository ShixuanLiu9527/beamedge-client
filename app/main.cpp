#include <QApplication>
#include <algorithm>
#include <cstdio>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QFont>
#include <QIcon>
#include <QPixmap>
#include <QSettings>
#include <QTimer>
#include "app_version.h"
#include "core/app_config.h"
#include "core/file_logger.h"
#include "ui/app_icon.h"
#include "ui/i18n.h"
#include "ui/main_window.h"
#include "ui/theme.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("BeamEdge"));
    QCoreApplication::setApplicationName(QStringLiteral("BeamEdge Client"));
    QCoreApplication::setApplicationVersion(QStringLiteral(BEAMEDGE_CLIENT_VERSION));
    QString log_error;
    if (!beamedge::client::initializeFileLogging(&log_error))
        std::fprintf(stderr, "BeamEdge Client: %s\n", log_error.toUtf8().constData());
    qInfo().noquote() << "BeamEdge Client" << BEAMEDGE_CLIENT_VERSION << "starting; log file:"
                      << beamedge::client::logFilePath();

    bool config_created = false;
    QString config_error;
    beamedge::client::AppConfig startup_config =
        beamedge::client::loadAppConfig(&config_created, &config_error);
    if (!startup_config.hasUiSettings)
    {
        const QSettings settings;
        startup_config.language =
            settings.value(QStringLiteral("ui/language"), startup_config.language).toString();
        startup_config.theme =
            settings.value(QStringLiteral("ui/theme"), startup_config.theme).toString();
        startup_config.language = startup_config.language.trimmed().toLower() == QStringLiteral("en")
                                      ? QStringLiteral("en")
                                      : QStringLiteral("zh");
        startup_config.theme = startup_config.theme.trimmed().toLower() == QStringLiteral("light")
                                   ? QStringLiteral("light")
                                   : QStringLiteral("dark");
        startup_config.hasUiSettings = true;
    }
    beamedge::client::I18n::initialize(startup_config.language);
    QApplication::setStyle(QStringLiteral("Fusion"));
    QFont app_font;
    app_font.setFamilies({QStringLiteral("Microsoft YaHei UI"),
                          QStringLiteral("Microsoft YaHei"),
                          QStringLiteral("Noto Sans CJK SC"),
                          QStringLiteral("Noto Sans SC"),
                          QStringLiteral("Noto Sans"),
                          QStringLiteral("Segoe UI")});
    app_font.setPointSize(10);
    app_font.setStyleHint(QFont::SansSerif);
    app_font.setHintingPreference(QFont::PreferFullHinting);
    app_font.setStyleStrategy(QFont::PreferAntialias);
    QApplication::setFont(app_font);
    app.setWindowIcon(beamedge::client::makeAppIcon());

    QCommandLineParser parser;
    parser.setApplicationDescription(I18N("BeamEdge 上位机"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption host_option(QStringLiteral("host"), I18N("服务器地址"), QStringLiteral("host"));
    const QCommandLineOption port_option(QStringLiteral("port"), I18N("服务器端口"), QStringLiteral("port"));
    const QCommandLineOption connect_option(QStringLiteral("connect"), I18N("启动后自动连接"));
    const QCommandLineOption playback_option(QStringLiteral("playback"), I18N("启动后打开 .ebf 回放"), QStringLiteral("file"));
    const QCommandLineOption scan_playback_option(QStringLiteral("scan-playback"), I18N("启动后打开 .escn 扫描回放"), QStringLiteral("file"));
    const QCommandLineOption screenshot_option(QStringLiteral("screenshot"), I18N("截图到文件后退出"), QStringLiteral("file"));
    const QCommandLineOption screenshot_delay_option(QStringLiteral("screenshot-delay"), I18N("截图前等待毫秒"), QStringLiteral("ms"), QStringLiteral("1500"));
    const QCommandLineOption tab_option(QStringLiteral("tab"), I18N("截图时标签页: 0=输出波形 1=空间扫描"), QStringLiteral("index"), QStringLiteral("0"));
    const QCommandLineOption language_option(QStringLiteral("lang"), I18N("界面语言: zh 或 en"), QStringLiteral("lang"));
    const QCommandLineOption theme_option(QStringLiteral("theme"), I18N("界面主题: dark 或 light"), QStringLiteral("theme"));
    parser.addOption(host_option);
    parser.addOption(port_option);
    parser.addOption(connect_option);
    parser.addOption(playback_option);
    parser.addOption(scan_playback_option);
    parser.addOption(screenshot_option);
    parser.addOption(screenshot_delay_option);
    parser.addOption(tab_option);
    parser.addOption(language_option);
    parser.addOption(theme_option);
    parser.process(app);
    QString language =
        parser.isSet(language_option)
            ? parser.value(language_option).trimmed().toLower()
            : startup_config.language;
    if (language != QStringLiteral("zh") && language != QStringLiteral("en"))
        language = startup_config.language;
    beamedge::client::I18n::initialize(language);
    QString theme = parser.isSet(theme_option)
                        ? parser.value(theme_option).trimmed().toLower()
                        : startup_config.theme;
    if (theme != QStringLiteral("light"))
        theme = QStringLiteral("dark");
    app.setStyleSheet(beamedge::client::appStyleSheet(theme == QStringLiteral("dark")));

    int exit_code = 0;
    {
        beamedge::client::MainWindow window(startup_config, config_created, config_error);
        window.show();
        if (parser.isSet(connect_option))
        {
            const QString host = parser.value(host_option);
            bool port_ok = false;
            const int port = parser.value(port_option).toInt(&port_ok);
            const bool valid_port = port_ok && port >= 1 && port <= 65535;
            QTimer::singleShot(0, &window, [&window, host, port, valid_port]()
                               {
                                   window.connectToServer(host.isEmpty() ? QStringLiteral("127.0.0.1") : host,
                                                          valid_port ? static_cast<quint16>(port) : 18080);
                               });
        }
        if (parser.isSet(playback_option))
        {
            const QString path = parser.value(playback_option);
            QTimer::singleShot(0, &window, [&window, path]()
                               { window.openPlayback(path); });
        }
        if (parser.isSet(scan_playback_option))
        {
            const QString path = parser.value(scan_playback_option);
            QTimer::singleShot(0, &window, [&window, path]()
                               { window.openScanPlayback(path); });
        }
        if (parser.isSet(tab_option))
        {
            bool tab_ok = false;
            const int tab = parser.value(tab_option).toInt(&tab_ok);
            window.setTabIndex(tab_ok ? tab : 0);
        }
        if (parser.isSet(screenshot_option))
        {
            bool delay_ok = false;
            const int delay = parser.value(screenshot_delay_option).toInt(&delay_ok);
            const QString path = parser.value(screenshot_option);
            QTimer::singleShot(delay_ok ? std::max(100, delay) : 1500, &window, [&window, &app, path]()
                               {
                                   window.grab().save(path);
                                   app.quit();
                               });
        }
        exit_code = app.exec();
    }
    beamedge::client::shutdownFileLogging();
    return exit_code;
}
