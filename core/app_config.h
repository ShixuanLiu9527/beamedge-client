#ifndef BEAMEDGE_CLIENT_APP_CONFIG_H
#define BEAMEDGE_CLIENT_APP_CONFIG_H

#include <QtGlobal>
#include <QString>

namespace beamedge
{
    namespace client
    {
        /** Direct-link DHCP mode: the board keeps this address and serves DHCP. */
        inline QString defaultServerHost() { return QStringLiteral("192.168.50.10"); }
        inline quint16 defaultServerPort() { return 8080; }
        inline quint16 defaultUpdatePort() { return 8081; }
        inline QString defaultScanTaper() { return QStringLiteral("chebyshev"); }
        inline double defaultScanTaperSidelobeDb() { return 30.0; }
        inline QString defaultScanWeighting() { return QStringLiteral("Z"); }
        inline QString defaultPowerMode() { return QStringLiteral("performance"); }
        inline bool isValidPowerMode(const QString &mode)
        {
            return mode == QStringLiteral("performance") ||
                   mode == QStringLiteral("balanced") ||
                   mode == QStringLiteral("low_power");
        }

        struct AppConfig
        {
            QString host = defaultServerHost();
            quint16 port = defaultServerPort();
            quint16 updatePort = defaultUpdatePort();
            QString updateToken = QStringLiteral("beamedge-update");
            int connectTimeoutMs = 3000;
            int commandTimeoutMs = 5000;
            bool autoReconnect = true;
            bool checkUpdatesOnStartup = true;
            bool mutualExclusion = false;
            QString powerMode = defaultPowerMode();
            int heartbeatIntervalMs = 2000;
            int heartbeatTimeoutMs = 8000;
            int dataTimeoutMs = 10000;
            int historySeconds = 60;
            int defaultWindowSeconds = 10;
            int beamQueueFrames = 256;
            QString recordingDirectory = QStringLiteral("recordings");
            int recordingBitDepth = 16;
            int heatmapResolution = 256;
            int scanPointsHalf = 100;
            double scanAltMinDeg = 15.0;
            QString scanAlgorithm = QStringLiteral("cbf");
            QString scanTaper = defaultScanTaper();
            QString scanWeighting = defaultScanWeighting();

            double algorithmSamplingFrequency = 10000.0;
            double algorithmWaveVelocity = 346.0;
            double algorithmLowerFrequency = 500.0;
            double algorithmUpperFrequency = 3000.0;
            double algorithmSnapshotWindow = 200.0;
            double algorithmCovarianceAverage = 0.8;

            QString language = QStringLiteral("zh");
            QString theme = QStringLiteral("dark");

            /** Runtime-only flags: true when the saved JSON contained these sections. */
            bool hasAlgorithmSettings = false;
            bool hasUiSettings = false;
        };

        /** Basic host validation for user-supplied addresses. */
        bool isValidHost(const QString &host);

        /** Per-user config path, e.g. %LOCALAPPDATA%/BeamEdge/BeamEdge Client/client_config.json. */
        QString appConfigFilePath();
        QString defaultRecordingDirectory();

        /** Loads the per-user config, creating it from the bundled template on first run. */
        AppConfig loadAppConfig(bool *created = nullptr, QString *error = nullptr);
        AppConfig loadAppConfigFrom(const QString &path, bool *created = nullptr, QString *error = nullptr);

        bool saveAppConfig(const AppConfig &config, QString *error = nullptr);
        bool saveAppConfigTo(const AppConfig &config, const QString &path, QString *error = nullptr);
    }
}

#endif
