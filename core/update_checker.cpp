#include "core/update_checker.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

beamedge::client::UpdateChecker::UpdateChecker(QObject *parent)
    : QObject(parent),
      manager_(new QNetworkAccessManager(this))
{
}

void beamedge::client::UpdateChecker::checkLatest()
{
    if (this->checking_)
        return;
    this->checking_ = true;

    QNetworkRequest request(QUrl(
        QStringLiteral("https://api.github.com/repos/ShixuanLiu9527/beamedge-client/releases/latest")));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("BeamEdge-Client"));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    request.setTransferTimeout(8000);

    QNetworkReply *reply = this->manager_->get(request);
    connect(reply, &QNetworkReply::finished, this,
            [this, reply]()
            { this->handleReply(reply); });
}

void beamedge::client::UpdateChecker::handleReply(QNetworkReply *reply)
{
    this->checking_ = false;
    const QByteArray body = reply->readAll();
    const QNetworkReply::NetworkError network_error = reply->error();
    const QString network_message = reply->errorString();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    reply->deleteLater();

    if (network_error != QNetworkReply::NoError || status < 200 || status >= 300)
    {
        emit this->finished(false, QString(), QString(), QString(),
                            network_error != QNetworkReply::NoError
                                ? network_message
                                : QStringLiteral("HTTP %1").arg(status));
        return;
    }

    QJsonParseError parse_error;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !document.isObject())
    {
        emit this->finished(false, QString(), QString(), QString(),
                            QStringLiteral("Invalid GitHub response"));
        return;
    }
    const QJsonObject release = document.object();
    QString version = release.value(QStringLiteral("tag_name")).toString();
    if (version.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
        version.remove(0, 1);
    const QString url = release.value(QStringLiteral("html_url")).toString();
    QString notes = release.value(QStringLiteral("body")).toString();
    if (notes.size() > 12000)
        notes = notes.left(12000) + QStringLiteral("\n...");
    if (version.isEmpty() || url.isEmpty())
    {
        emit this->finished(false, QString(), QString(), QString(),
                            QStringLiteral("Release metadata is incomplete"));
        return;
    }
    emit this->finished(true, version, url, notes, QString());
}
