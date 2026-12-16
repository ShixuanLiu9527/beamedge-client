#include "core/file_hash.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>

bool beamedge::client::computeFileSha256(const QString &path,
                                         QString *sha256,
                                         qint64 *sizeBytes,
                                         QString *error)
{
    if (error != nullptr)
        error->clear();
    if (sha256 != nullptr)
        sha256->clear();
    if (sizeBytes != nullptr)
        *sizeBytes = 0;
    if (path.trimmed().isEmpty())
    {
        if (error != nullptr)
            *error = QStringLiteral("文件路径为空");
        return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        if (error != nullptr)
            *error = QStringLiteral("无法打开文件 %1: %2").arg(path, file.errorString());
        return false;
    }

    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 total = 0;
    while (!file.atEnd())
    {
        const QByteArray chunk = file.read(1024 * 1024);
        if (chunk.isEmpty() && file.error() != QFileDevice::NoError)
        {
            if (error != nullptr)
                *error = QStringLiteral("读取文件失败 %1: %2").arg(path, file.errorString());
            return false;
        }
        hash.addData(chunk);
        total += chunk.size();
    }
    if (file.size() >= 0 && total != file.size())
    {
        if (error != nullptr)
            *error = QStringLiteral("读取文件长度不完整: %1").arg(path);
        return false;
    }
    if (sha256 != nullptr)
        *sha256 = QString::fromLatin1(hash.result().toHex());
    if (sizeBytes != nullptr)
        *sizeBytes = total;
    return true;
}
