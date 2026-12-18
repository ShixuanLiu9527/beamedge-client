#ifndef BEAMEDGE_CLIENT_SERVER_RELEASE_CLIENT_H
#define BEAMEDGE_CLIENT_SERVER_RELEASE_CLIENT_H

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;
class QSaveFile;

namespace beamedge
{
    namespace client
    {
        struct ServerReleaseInfo
        {
            QString version;
            QString tag;
            QString packageName;
            QString packageUrl;
            QString checksumUrl;
            qint64 packageSize = 0;
            bool prerelease = false;
        };

        /** Parse the GitHub releases JSON array into server update candidates. */
        QList<ServerReleaseInfo> parseServerReleases(const QByteArray &json,
                                                     QString *error = nullptr);

        /** Queries beamedge-server GitHub releases and downloads update assets. */
        class ServerReleaseClient : public QObject
        {
            Q_OBJECT

        public:
            explicit ServerReleaseClient(QObject *parent = nullptr);
            ~ServerReleaseClient() override;

            ServerReleaseClient(const ServerReleaseClient &) = delete;
            ServerReleaseClient &operator=(const ServerReleaseClient &) = delete;

            void fetchReleases();
            void downloadFile(const QUrl &url, const QString &destinationPath);
            void cancelDownload();
            bool isFetching() const { return this->fetchReply_ != nullptr; }
            bool isDownloading() const { return this->downloadReply_ != nullptr; }

        signals:
            void releasesReady(bool ok,
                               const QList<ServerReleaseInfo> &releases,
                               const QString &error);
            void downloadProgress(qint64 received, qint64 total);
            void downloadReady(bool ok, const QString &path, const QString &error);

        private:
            void handleReleasesReply(QNetworkReply *reply);
            void handleDownloadFinished();

            QNetworkAccessManager *manager_ = nullptr;
            QNetworkReply *fetchReply_ = nullptr;
            QNetworkReply *downloadReply_ = nullptr;
            QSaveFile *downloadFile_ = nullptr;
            QString downloadPath_;
            bool downloadCancelled_ = false;
        };
    }
}

#endif
