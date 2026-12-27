#include "core/server_release_client.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>

namespace
{
    void SetError(QString *error, const QString &message)
    {
        if (error != nullptr)
            *error = message;
    }
}

QList<beamedge::client::ServerReleaseInfo> beamedge::client::parseServerReleases(
    const QByteArray &json, QString *error)
{
    SetError(error, QString());
    QList<ServerReleaseInfo> releases;
    QJsonParseError parse_error;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !document.isArray())
    {
        SetError(error, QStringLiteral("Failed to parse server release list"));
        return releases;
    }

    const QJsonArray array = document.array();
    for (const QJsonValue &value : array)
    {
        if (!value.isObject())
            continue;
        const QJsonObject object = value.toObject();
        if (object.value(QStringLiteral("draft")).toBool(false))
            continue;
        const QString tag = object.value(QStringLiteral("tag_name")).toString().trimmed();
        if (tag.isEmpty())
            continue;
        QString version = tag;
        if (version.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
            version.remove(0, 1);
        if (version.isEmpty())
            continue;

        const QString expected_name =
            QStringLiteral("BeamEdge-Server-%1-aarch64.tar.gz").arg(version);
        ServerReleaseInfo info;
        info.version = version;
        info.tag = tag;
        info.prerelease = object.value(QStringLiteral("prerelease")).toBool(false);
        const QJsonArray assets = object.value(QStringLiteral("assets")).toArray();
        for (const QJsonValue &asset_value : assets)
        {
            const QJsonObject asset = asset_value.toObject();
            const QString name = asset.value(QStringLiteral("name")).toString();
            const QString url = asset.value(QStringLiteral("browser_download_url")).toString();
            if (url.isEmpty())
                continue;
            if (name == QStringLiteral("SHA256SUMS.txt"))
            {
                info.checksumUrl = url;
            }
            else if (name == expected_name ||
                     (info.packageName.isEmpty() &&
                      name.startsWith(QStringLiteral("BeamEdge-Server-"), Qt::CaseInsensitive) &&
                      name.endsWith(QStringLiteral("-aarch64.tar.gz"), Qt::CaseInsensitive)))
            {
                info.packageName = name;
                info.packageUrl = url;
                info.packageSize = static_cast<qint64>(
                    asset.value(QStringLiteral("size")).toDouble(0.0));
            }
        }
        if (!info.packageName.isEmpty() && !info.checksumUrl.isEmpty())
            releases.append(info);
    }
    if (releases.isEmpty())
        SetError(error, QStringLiteral("No available server release found"));
    return releases;
}

beamedge::client::ServerReleaseClient::ServerReleaseClient(QObject *parent)
    : QObject(parent),
      manager_(new QNetworkAccessManager(this))
{
}

beamedge::client::ServerReleaseClient::~ServerReleaseClient()
{
    if (this->downloadReply_ != nullptr)
    {
        QNetworkReply *reply = this->downloadReply_;
        this->downloadReply_ = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    if (this->fetchReply_ != nullptr)
    {
        QNetworkReply *reply = this->fetchReply_;
        this->fetchReply_ = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    if (this->downloadFile_ != nullptr)
    {
        this->downloadFile_->cancelWriting();
        delete this->downloadFile_;
        this->downloadFile_ = nullptr;
        if (!this->downloadPath_.isEmpty())
            QFile::remove(this->downloadPath_);
    }
}

void beamedge::client::ServerReleaseClient::fetchReleases()
{
    if (this->fetchReply_ != nullptr)
        return;
    QNetworkRequest request(QUrl(
        QStringLiteral("https://api.github.com/repos/ShixuanLiu9527/beamedge-server/releases?per_page=50")));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("BeamEdge-Client"));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    request.setTransferTimeout(10000);
    this->fetchReply_ = this->manager_->get(request);
    QNetworkReply *reply = this->fetchReply_;
    connect(reply, &QNetworkReply::finished, this, [this, reply]()
            {
                if (this->fetchReply_ == reply)
                    this->fetchReply_ = nullptr;
                this->handleReleasesReply(reply);
            });
}

void beamedge::client::ServerReleaseClient::handleReleasesReply(QNetworkReply *reply)
{
    const QByteArray body = reply->readAll();
    const QNetworkReply::NetworkError network_error = reply->error();
    const QString network_message = reply->errorString();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    reply->deleteLater();

    if (network_error != QNetworkReply::NoError || status < 200 || status >= 300)
    {
        emit this->releasesReady(
            false, QList<ServerReleaseInfo>(),
            network_error != QNetworkReply::NoError
                ? network_message
                : QStringLiteral("HTTP %1").arg(status));
        return;
    }
    QString parse_error;
    const QList<ServerReleaseInfo> releases = parseServerReleases(body, &parse_error);
    emit this->releasesReady(releases.isEmpty() ? false : true, releases, parse_error);
}

void beamedge::client::ServerReleaseClient::downloadFile(const QUrl &url,
                                                         const QString &destinationPath)
{
    if (this->downloadReply_ != nullptr)
    {
        QNetworkReply *old_reply = this->downloadReply_;
        this->downloadReply_ = nullptr;
        old_reply->disconnect(this);
        old_reply->abort();
        old_reply->deleteLater();
    }
    if (this->downloadFile_ != nullptr)
    {
        const QString old_path = this->downloadPath_;
        this->downloadFile_->cancelWriting();
        delete this->downloadFile_;
        this->downloadFile_ = nullptr;
        if (!old_path.isEmpty())
            QFile::remove(old_path);
    }
    this->downloadPath_ = destinationPath;
    this->downloadCancelled_ = false;

    const QFileInfo info(destinationPath);
    if (!QDir().mkpath(info.absolutePath()))
    {
        emit this->downloadReady(false, destinationPath, QStringLiteral("Failed to create download directory"));
        return;
    }
    auto *file = new QSaveFile(destinationPath);
    if (!file->open(QIODevice::WriteOnly))
    {
        const QString message = file->errorString();
        delete file;
        emit this->downloadReady(false, destinationPath, message);
        return;
    }
    this->downloadFile_ = file;

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("BeamEdge-Client"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);

    this->downloadReply_ = this->manager_->get(request);
    QNetworkReply *reply = this->downloadReply_;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply]()
            {
                if (this->downloadFile_ != nullptr)
                    this->downloadFile_->write(reply->readAll());
            });
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total)
            { emit this->downloadProgress(received, total); });
    connect(reply, &QNetworkReply::finished, this, [this, reply]()
            {
                if (reply != this->downloadReply_)
                {
                    reply->deleteLater();
                    return;
                }
                this->handleDownloadFinished();
            });
}

void beamedge::client::ServerReleaseClient::cancelDownload()
{
    if (this->downloadReply_ != nullptr)
    {
        this->downloadCancelled_ = true;
        this->downloadReply_->abort();
    }
}

void beamedge::client::ServerReleaseClient::handleDownloadFinished()
{
    QNetworkReply *reply = this->downloadReply_;
    if (reply == nullptr)
        return;
    this->downloadReply_ = nullptr;

    const bool cancelled = this->downloadCancelled_;
    this->downloadCancelled_ = false;
    const QNetworkReply::NetworkError network_error = reply->error();
    const QString network_message = reply->errorString();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    QString error;
    if (this->downloadFile_ != nullptr)
    {
        this->downloadFile_->write(reply->readAll());
        if (cancelled || network_error == QNetworkReply::OperationCanceledError)
        {
            this->downloadFile_->cancelWriting();
            QFile::remove(this->downloadPath_);
            error = QStringLiteral("cancelled");
        }
        else if (network_error != QNetworkReply::NoError || status < 200 || status >= 300)
        {
            this->downloadFile_->cancelWriting();
            QFile::remove(this->downloadPath_);
            error = network_error != QNetworkReply::NoError
                        ? network_message
                        : QStringLiteral("HTTP %1").arg(status);
        }
        else if (!this->downloadFile_->commit())
        {
            error = this->downloadFile_->errorString();
        }
        delete this->downloadFile_;
        this->downloadFile_ = nullptr;
    }
    reply->deleteLater();
    emit this->downloadReady(error.isEmpty(), this->downloadPath_, error);
}
