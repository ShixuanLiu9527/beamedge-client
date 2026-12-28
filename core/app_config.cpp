#include "core/app_config.h"

#include <algorithm>
#include <cmath>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>

namespace
{
    int ReadInt(const QJsonObject &object, const QString &key, int fallback)
    {
        const QJsonValue value = object.value(key);
        if (value.isDouble())
            return value.toInt(fallback);
        if (value.isString())
        {
            bool ok = false;
            const int parsed = value.toString().toInt(&ok);
            return ok ? parsed : fallback;
        }
        return fallback;
    }

    bool ReadBool(const QJsonObject &object, const QString &key, bool fallback)
    {
        const QJsonValue value = object.value(key);
        if (value.isBool())
            return value.toBool();
        if (value.isDouble())
            return value.toInt() != 0;
        if (value.isString())
        {
            const QString text = value.toString().trimmed().toLower();
            if (text == QStringLiteral("true") || text == QStringLiteral("1"))
                return true;
            if (text == QStringLiteral("false") || text == QStringLiteral("0"))
                return false;
        }
        return fallback;
    }

    QString ReadString(const QJsonObject &object, const QString &key, const QString &fallback)
    {
        const QJsonValue value = object.value(key);
        return value.isString() ? value.toString() : fallback;
    }

    double ReadDouble(const QJsonObject &object, const QString &key, double fallback)
    {
        const QJsonValue value = object.value(key);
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

    quint16 ReadPort(const QJsonObject &object, const QString &key, quint16 fallback)
    {
        const int value = ReadInt(object, key, -1);
        if (value < 1 || value > 65535)
            return fallback;
        return static_cast<quint16>(value);
    }

    QString FindSeedConfig()
    {
        const QString app_dir = QCoreApplication::applicationDirPath();
        const QStringList candidates = {
            app_dir + QStringLiteral("/client_config.json"),
            app_dir + QStringLiteral("/../docs/client_config.json"),
            app_dir + QStringLiteral("/../client_config.json"),
        };
        for (const QString &path : candidates)
        {
            if (QFile::exists(path))
                return path;
        }
        return QString();
    }

    void ApplyJson(const QJsonObject &root, beamedge::client::AppConfig &config)
    {
        const QJsonObject server = root.value(QStringLiteral("server")).toObject();
        config.host = ReadString(server, QStringLiteral("host"), config.host);
        config.port = ReadPort(server, QStringLiteral("port"), config.port);
        config.updatePort = ReadPort(server, QStringLiteral("update_port"), config.updatePort);
        config.updateToken = ReadString(server, QStringLiteral("update_token"), config.updateToken);
        config.connectTimeoutMs = ReadInt(server, QStringLiteral("connect_timeout_ms"), config.connectTimeoutMs);
        config.commandTimeoutMs = ReadInt(server, QStringLiteral("command_timeout_ms"), config.commandTimeoutMs);
        config.autoReconnect = ReadBool(server, QStringLiteral("auto_reconnect"), config.autoReconnect);
        config.heartbeatIntervalMs = ReadInt(server, QStringLiteral("heartbeat_interval_ms"), config.heartbeatIntervalMs);
        config.heartbeatTimeoutMs = ReadInt(server, QStringLiteral("heartbeat_timeout_ms"), config.heartbeatTimeoutMs);
        config.dataTimeoutMs = ReadInt(server, QStringLiteral("data_timeout_ms"), config.dataTimeoutMs);

        const QJsonObject update = root.value(QStringLiteral("update")).toObject();
        config.checkUpdatesOnStartup =
            ReadBool(update, QStringLiteral("check_on_startup"), config.checkUpdatesOnStartup);

        const QJsonObject performance = root.value(QStringLiteral("performance")).toObject();
        config.mutualExclusion =
            ReadBool(performance, QStringLiteral("mutual_exclusion"), config.mutualExclusion);
        config.powerMode =
            ReadString(performance, QStringLiteral("power_mode"), config.powerMode);

        const QJsonObject waveform = root.value(QStringLiteral("waveform")).toObject();
        config.historySeconds = ReadInt(waveform, QStringLiteral("history_seconds"), config.historySeconds);
        config.defaultWindowSeconds = ReadInt(waveform, QStringLiteral("default_window_seconds"), config.defaultWindowSeconds);
        config.beamQueueFrames = ReadInt(waveform, QStringLiteral("queue_frames"), config.beamQueueFrames);

        const QJsonObject recording = root.value(QStringLiteral("recording")).toObject();
        config.recordingDirectory = ReadString(recording, QStringLiteral("directory"), config.recordingDirectory);
        config.recordingBitDepth = ReadInt(recording, QStringLiteral("bit_depth"), config.recordingBitDepth);

        const QJsonObject heatmap = root.value(QStringLiteral("heatmap")).toObject();
        config.heatmapResolution = ReadInt(heatmap, QStringLiteral("resolution"), config.heatmapResolution);

        const QJsonObject scan = root.value(QStringLiteral("scan")).toObject();
        config.scanPointsHalf = ReadInt(scan, QStringLiteral("points_half"), config.scanPointsHalf);
        config.scanAltMinDeg = ReadDouble(scan, QStringLiteral("alt_min_deg"), config.scanAltMinDeg);
        config.scanAlgorithm = ReadString(scan, QStringLiteral("algorithm"), config.scanAlgorithm);
        config.scanTaper = ReadString(scan, QStringLiteral("taper"), config.scanTaper);
        config.scanWeighting = ReadString(scan, QStringLiteral("weighting"), config.scanWeighting);

        const QJsonObject algorithm = root.value(QStringLiteral("algorithm")).toObject();
        if (!algorithm.isEmpty())
        {
            config.hasAlgorithmSettings = true;
            config.algorithmSamplingFrequency =
                ReadDouble(algorithm, QStringLiteral("fs"), config.algorithmSamplingFrequency);
            config.algorithmWaveVelocity =
                ReadDouble(algorithm, QStringLiteral("wave_velocity"), config.algorithmWaveVelocity);
            config.algorithmLowerFrequency =
                ReadDouble(algorithm, QStringLiteral("lower_frequency"), config.algorithmLowerFrequency);
            config.algorithmUpperFrequency =
                ReadDouble(algorithm, QStringLiteral("upper_frequency"), config.algorithmUpperFrequency);
            config.algorithmSnapshotWindow =
                ReadDouble(algorithm, QStringLiteral("snapshot_window_size"), config.algorithmSnapshotWindow);
            config.algorithmCovarianceAverage =
                ReadDouble(algorithm, QStringLiteral("covariance_average_index"),
                           config.algorithmCovarianceAverage);
        }

        const QJsonObject ui = root.value(QStringLiteral("ui")).toObject();
        if (!ui.isEmpty())
        {
            config.hasUiSettings = true;
            config.language = ReadString(ui, QStringLiteral("language"), config.language);
            config.theme = ReadString(ui, QStringLiteral("theme"), config.theme);
        }
    }

    void Normalize(beamedge::client::AppConfig &config)
    {
        config.host = config.host.trimmed();
        if (!beamedge::client::isValidHost(config.host))
            config.host = beamedge::client::defaultServerHost();
        if (config.port == 0)
            config.port = beamedge::client::defaultServerPort();
        if (config.updatePort == 0)
            config.updatePort = beamedge::client::defaultUpdatePort();
        config.updateToken = config.updateToken.trimmed();
        config.connectTimeoutMs = qBound(500, config.connectTimeoutMs, 30000);
        config.commandTimeoutMs = qBound(500, config.commandTimeoutMs, 30000);
        config.heartbeatIntervalMs = qBound(500, config.heartbeatIntervalMs, 30000);
        config.heartbeatTimeoutMs = qBound(config.heartbeatIntervalMs,
                                          config.heartbeatTimeoutMs, 120000);
        config.dataTimeoutMs = qBound(2000, config.dataTimeoutMs, 120000);
        config.historySeconds = qBound(5, config.historySeconds, 300);
        config.defaultWindowSeconds = qBound(1, config.defaultWindowSeconds, config.historySeconds);
        config.beamQueueFrames = qBound(32, config.beamQueueFrames, 4096);
        if (config.recordingBitDepth != 16 && config.recordingBitDepth != 32)
            config.recordingBitDepth = 16;
        config.heatmapResolution = qBound(64, config.heatmapResolution, 1024);
        config.scanPointsHalf = qBound(1, config.scanPointsHalf, 10000);
        config.scanAltMinDeg = qBound(1.0, config.scanAltMinDeg, 90.0);
        config.powerMode = config.powerMode.trimmed().toLower();
        if (!beamedge::client::isValidPowerMode(config.powerMode))
            config.powerMode = beamedge::client::defaultPowerMode();
        // BeamEdge Server v1.3.3+ implements CBF-only spatial scanning.
        config.scanAlgorithm = QStringLiteral("cbf");
        config.scanTaper = config.scanTaper.trimmed().toLower();
        if (config.scanTaper != QStringLiteral("chebyshev") && config.scanTaper != QStringLiteral("none"))
            config.scanTaper = beamedge::client::defaultScanTaper();
        config.scanWeighting = config.scanWeighting.trimmed().toUpper();
        if (config.scanWeighting != QStringLiteral("Z") &&
            config.scanWeighting != QStringLiteral("A") &&
            config.scanWeighting != QStringLiteral("B"))
            config.scanWeighting = beamedge::client::defaultScanWeighting();
        config.recordingDirectory = config.recordingDirectory.trimmed();
        if (config.recordingDirectory.isEmpty())
            config.recordingDirectory = beamedge::client::defaultRecordingDirectory();

        if (!std::isfinite(config.algorithmSamplingFrequency))
            config.algorithmSamplingFrequency = 10000.0;
        config.algorithmSamplingFrequency = qBound(10.0, config.algorithmSamplingFrequency, 120000.0);
        if (!std::isfinite(config.algorithmWaveVelocity))
            config.algorithmWaveVelocity = 346.0;
        config.algorithmWaveVelocity = qBound(1.0, config.algorithmWaveVelocity, 100000.0);
        const double half_fs = config.algorithmSamplingFrequency / 2.0;
        const double max_frequency = std::max(0.1, half_fs - 0.1);
        if (!std::isfinite(config.algorithmLowerFrequency) || config.algorithmLowerFrequency <= 0.0)
            config.algorithmLowerFrequency = 500.0;
        if (!std::isfinite(config.algorithmUpperFrequency) || config.algorithmUpperFrequency <= 0.0)
            config.algorithmUpperFrequency = 3000.0;
        config.algorithmLowerFrequency = qBound(0.1, config.algorithmLowerFrequency,
                                               std::max(0.1, max_frequency - 0.1));
        const double upper_floor =
            std::min(max_frequency, config.algorithmLowerFrequency + 0.1);
        config.algorithmUpperFrequency = qBound(upper_floor, config.algorithmUpperFrequency,
                                               max_frequency);
        if (!std::isfinite(config.algorithmSnapshotWindow))
            config.algorithmSnapshotWindow = 200.0;
        config.algorithmSnapshotWindow = qBound(1.0, config.algorithmSnapshotWindow, 1000000.0);
        if (!std::isfinite(config.algorithmCovarianceAverage))
            config.algorithmCovarianceAverage = 0.8;
        config.algorithmCovarianceAverage = qBound(0.0, config.algorithmCovarianceAverage, 0.9);

        config.language = config.language.trimmed().toLower();
        if (config.language != QStringLiteral("en"))
            config.language = QStringLiteral("zh");
        config.theme = config.theme.trimmed().toLower();
        if (config.theme != QStringLiteral("light"))
            config.theme = QStringLiteral("dark");
    }

    QJsonObject ConfigToJson(const beamedge::client::AppConfig &config)
    {
        QJsonObject server;
        server["host"] = config.host;
        server["port"] = static_cast<int>(config.port);
        server["update_port"] = static_cast<int>(config.updatePort);
        server["update_token"] = config.updateToken;
        server["connect_timeout_ms"] = config.connectTimeoutMs;
        server["command_timeout_ms"] = config.commandTimeoutMs;
        server["auto_reconnect"] = config.autoReconnect;
        server["heartbeat_interval_ms"] = config.heartbeatIntervalMs;
        server["heartbeat_timeout_ms"] = config.heartbeatTimeoutMs;
        server["data_timeout_ms"] = config.dataTimeoutMs;

        QJsonObject update;
        update["check_on_startup"] = config.checkUpdatesOnStartup;

        QJsonObject performance;
        performance["mutual_exclusion"] = config.mutualExclusion;
        performance["power_mode"] = config.powerMode;

        QJsonObject waveform;
        waveform["history_seconds"] = config.historySeconds;
        waveform["default_window_seconds"] = config.defaultWindowSeconds;
        waveform["queue_frames"] = config.beamQueueFrames;

        QJsonObject recording;
        recording["directory"] = config.recordingDirectory;
        recording["bit_depth"] = config.recordingBitDepth;

        QJsonObject heatmap;
        heatmap["resolution"] = config.heatmapResolution;

        QJsonObject scan;
        scan["points_half"] = config.scanPointsHalf;
        scan["alt_min_deg"] = config.scanAltMinDeg;
        scan["algorithm"] = config.scanAlgorithm;
        scan["taper"] = config.scanTaper;
        scan["weighting"] = config.scanWeighting;

        QJsonObject ui;
        ui["language"] = config.language;
        ui["theme"] = config.theme;

        QJsonObject root;
        root["config_version"] = 1;
        root["server"] = server;
        root["update"] = update;
        root["performance"] = performance;
        root["waveform"] = waveform;
        root["recording"] = recording;
        root["heatmap"] = heatmap;
        root["scan"] = scan;
        root["ui"] = ui;
        if (config.hasAlgorithmSettings)
        {
            QJsonObject algorithm;
            algorithm["fs"] = config.algorithmSamplingFrequency;
            algorithm["wave_velocity"] = config.algorithmWaveVelocity;
            algorithm["lower_frequency"] = config.algorithmLowerFrequency;
            algorithm["upper_frequency"] = config.algorithmUpperFrequency;
            algorithm["snapshot_window_size"] = config.algorithmSnapshotWindow;
            algorithm["covariance_average_index"] = config.algorithmCovarianceAverage;
            root["algorithm"] = algorithm;
        }
        return root;
    }
}

bool beamedge::client::isValidHost(const QString &host)
{
    const QString value = host.trimmed();
    if (value.isEmpty() || value.size() > 253)
        return false;
    for (const QChar ch : value)
    {
        if (ch.isSpace() || ch.category() == QChar::Other_Control)
            return false;
    }

    QHostAddress address;
    if (address.setAddress(value))
        return true;

    static const QRegularExpression hostname_pattern(QStringLiteral("^[A-Za-z0-9.-]+$"));
    if (!hostname_pattern.match(value).hasMatch())
        return false;
    const QStringList labels = value.split(QLatin1Char('.'));
    for (const QString &label : labels)
    {
        if (label.isEmpty() || label.size() > 63 ||
            !label.front().isLetterOrNumber() ||
            !label.back().isLetterOrNumber())
            return false;
    }
    return true;
}

QString beamedge::client::appConfigFilePath()
{
    QString directory = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (directory.isEmpty())
        directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (directory.isEmpty())
        directory = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("config"));
    return QDir(directory).filePath(QStringLiteral("client_config.json"));
}

QString beamedge::client::defaultRecordingDirectory()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (base.isEmpty())
        base = QCoreApplication::applicationDirPath();
    return QDir(base).filePath(QStringLiteral("BeamEdge/recordings"));
}

beamedge::client::AppConfig beamedge::client::loadAppConfig(bool *created, QString *error)
{
    return loadAppConfigFrom(appConfigFilePath(), created, error);
}

beamedge::client::AppConfig beamedge::client::loadAppConfigFrom(const QString &path,
                                                          bool *created,
                                                          QString *error)
{
    if (error != nullptr)
        error->clear();
    if (created != nullptr)
        *created = false;

    AppConfig config;
    if (QFile::exists(path))
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
        {
            if (error != nullptr)
                *error = QStringLiteral("Failed to read config file %1: %2").arg(path, file.errorString());
            Normalize(config);
            return config;
        }
        QJsonParseError parse_error;
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parse_error);
        if (parse_error.error != QJsonParseError::NoError || !document.isObject())
        {
            if (error != nullptr)
                *error = QStringLiteral("Invalid config JSON (%1): %2").arg(path, parse_error.errorString());
            Normalize(config);
            return config;
        }
        ApplyJson(document.object(), config);
        Normalize(config);
        return config;
    }

    const QString seed_path = FindSeedConfig();
    if (!seed_path.isEmpty())
    {
        QFile seed(seed_path);
        if (seed.open(QIODevice::ReadOnly))
        {
            const QJsonDocument document = QJsonDocument::fromJson(seed.readAll());
            if (document.isObject())
                ApplyJson(document.object(), config);
        }
    }
    else
    {
        config.recordingDirectory = defaultRecordingDirectory();
    }
    Normalize(config);

    QString save_error;
    if (!saveAppConfigTo(config, path, &save_error))
    {
        if (error != nullptr)
            *error = QStringLiteral("Failed to create config file: %1").arg(save_error);
        return config;
    }
    if (created != nullptr)
        *created = true;
    return config;
}

bool beamedge::client::saveAppConfig(const AppConfig &config, QString *error)
{
    return saveAppConfigTo(config, appConfigFilePath(), error);
}

bool beamedge::client::saveAppConfigTo(const AppConfig &config, const QString &path, QString *error)
{
    if (error != nullptr)
        error->clear();
    if (path.trimmed().isEmpty())
    {
        if (error != nullptr)
            *error = QStringLiteral("Config path is empty");
        return false;
    }

    AppConfig normalized = config;
    Normalize(normalized);

    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath()))
    {
        if (error != nullptr)
            *error = QStringLiteral("Failed to create config directory: %1").arg(info.absolutePath());
        return false;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        if (error != nullptr)
            *error = QStringLiteral("Failed to write config file %1: %2").arg(path, file.errorString());
        return false;
    }
    QByteArray json = QJsonDocument(ConfigToJson(normalized)).toJson(QJsonDocument::Indented);
    json.append('\n');
    if (file.write(json) != json.size())
    {
        const QString message = file.errorString();
        file.cancelWriting();
        if (error != nullptr)
            *error = QStringLiteral("Failed to write config file: %1").arg(message);
        return false;
    }
    if (!file.commit())
    {
        if (error != nullptr)
            *error = QStringLiteral("Failed to save config file: %1").arg(file.errorString());
        return false;
    }
    return true;
}
