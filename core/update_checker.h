#ifndef BEAMEDGE_CLIENT_UPDATE_CHECKER_H
#define BEAMEDGE_CLIENT_UPDATE_CHECKER_H

#include <QObject>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;

namespace beamedge
{
    namespace client
    {
        /** Queries the latest GitHub release; download/install stays manual. */
        class UpdateChecker : public QObject
        {
            Q_OBJECT

        public:
            explicit UpdateChecker(QObject *parent = nullptr);

            void checkLatest();
            bool isChecking() const { return this->checking_; }

        signals:
            void finished(bool ok, const QString &version, const QString &url,
                          const QString &notes, const QString &error);

        private:
            void handleReply(QNetworkReply *reply);

            QNetworkAccessManager *manager_ = nullptr;
            bool checking_ = false;
        };
    }
}

#endif
