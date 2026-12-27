#include "core/file_logger.h"

#include <cstdio>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <QStringList>

namespace
{
    constexpr qint64 kMaxLogBytes = 5 * 1024 * 1024;
    constexpr int kMaxArchivedLogs = 10;

    QMutex g_mutex;
    QFile g_file;
    QString g_path;
    qint64 g_bytes_written = 0;
    bool g_installed = false;

    const char *LevelName(QtMsgType type)
    {
        switch (type)
        {
        case QtDebugMsg:
            return "D";
        case QtInfoMsg:
            return "I";
        case QtWarningMsg:
            return "W";
        case QtCriticalMsg:
            return "C";
        case QtFatalMsg:
            return "F";
        }
        return "?";
    }

    void PruneArchivesLocked(const QString &directory)
    {
        QDir dir(directory);
        const QStringList archives = dir.entryList(
            QStringList{QStringLiteral("client-*.log")}, QDir::Files, QDir::Time);
        for (int i = kMaxArchivedLogs; i < archives.size(); ++i)
            QFile::remove(dir.filePath(archives[i]));
    }

    QString NextArchivePathLocked(const QString &directory, const QDateTime &timestamp)
    {
        const QString base = QStringLiteral("client-") +
                             timestamp.toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
        QString path = QDir(directory).filePath(base + QStringLiteral(".log"));
        int suffix = 1;
        while (QFile::exists(path))
        {
            path = QDir(directory).filePath(
                base + QStringLiteral("-%1.log").arg(suffix++));
        }
        return path;
    }

    bool OpenActiveLocked(const QString &path, QString *error)
    {
        g_file.setFileName(path);
        if (!g_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        {
            if (error != nullptr)
                *error = QStringLiteral("Failed to open log file %1: %2").arg(path, g_file.errorString());
            return false;
        }
        g_bytes_written = g_file.size();
        return true;
    }

    void RotateLocked()
    {
        if (!g_file.isOpen())
            return;
        const QString directory = QFileInfo(g_path).absolutePath();
        g_file.flush();
        g_file.close();
        const QString archive =
            NextArchivePathLocked(directory, QDateTime::currentDateTime());
        if (!QFile::rename(g_path, archive))
        {
            QString error;
            OpenActiveLocked(g_path, &error);
            return;
        }
        PruneArchivesLocked(directory);
        QString error;
        OpenActiveLocked(g_path, &error);
    }

    void WriteLogLine(const QString &line)
    {
        QMutexLocker locker(&g_mutex);
        if (!g_file.isOpen())
            return;
        const QByteArray bytes = line.toUtf8() + '\n';
        if (g_bytes_written > 0 && g_bytes_written + bytes.size() > kMaxLogBytes)
            RotateLocked();
        if (!g_file.isOpen())
            return;
        g_file.write(bytes);
        g_file.flush();
        g_bytes_written += bytes.size();
    }

    // Software logs must be English-only: no Chinese text is allowed in log
    // files. All qInfo/qWarning messages and emitted log strings must already
    // be English before they reach this handler.
    void MessageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
    {
        Q_UNUSED(context);
        const QString line = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")) +
                             QStringLiteral(" [") + QString::fromLatin1(LevelName(type)) +
                             QStringLiteral("] ") + message;
        WriteLogLine(line);
        if (type == QtFatalMsg)
            std::abort();
    }
}

QString beamedge::client::logFilePath()
{
    QString directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (directory.isEmpty())
        directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (directory.isEmpty())
        directory = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("logs"));
    else
        directory = QDir(directory).filePath(QStringLiteral("logs"));
    return QDir(directory).filePath(QStringLiteral("client.log"));
}

bool beamedge::client::initializeFileLogging(QString *error)
{
    if (error != nullptr)
        error->clear();

    QMutexLocker locker(&g_mutex);
    if (g_installed)
        return true;

    const QString path = logFilePath();
    const QFileInfo info(path);
    const QString directory = info.absolutePath();
    if (!QDir().mkpath(directory))
    {
        if (error != nullptr)
            *error = QStringLiteral("Failed to create log directory: ") + directory;
        return false;
    }

    if (info.exists())
    {
        if (info.size() > 0)
        {
            const QString archive =
                NextArchivePathLocked(directory, QDateTime::currentDateTime());
            QFile::rename(path, archive);
        }
        else
        {
            QFile::remove(path);
        }
    }
    PruneArchivesLocked(directory);

    if (!OpenActiveLocked(path, error))
        return false;
    g_path = path;
    qInstallMessageHandler(MessageHandler);
    g_installed = true;
    return true;
}

void beamedge::client::shutdownFileLogging()
{
    QMutexLocker locker(&g_mutex);
    if (!g_installed)
        return;
    qInstallMessageHandler(nullptr);
    g_file.close();
    g_installed = false;
}
