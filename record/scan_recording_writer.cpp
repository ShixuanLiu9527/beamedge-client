#include "record/scan_recording_writer.h"

#include <chrono>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include "record/recording_file.h"
#include "record/scan_format.h"

beamedge::client::ScanRecordingWriter::ScanRecordingWriter() = default;

beamedge::client::ScanRecordingWriter::~ScanRecordingWriter()
{
    this->stop();
}

void beamedge::client::ScanRecordingWriter::setErrorCallback(ErrorCallback callback)
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->errorCallback_ = std::move(callback);
}

bool beamedge::client::ScanRecordingWriter::start(const QString &path, const QJsonObject &metadata, int queueFrames)
{
    Q_UNUSED(queueFrames);
    if (path.trimmed().isEmpty())
    {
        this->setError(QStringLiteral("Scan recording path is empty"));
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        if (this->running_.load())
        {
            this->lastError_ = QStringLiteral("Previous scan recording is still saving in background; please wait");
            return false;
        }
    }
    if (this->thread_.joinable())
        this->thread_.join();

    QString finalPath = path;
    if (!finalPath.endsWith(QStringLiteral(".escn"), Qt::CaseInsensitive))
        finalPath += QStringLiteral(".escn");
    const QFileInfo info(finalPath);
    if (!QDir().mkpath(info.absolutePath()))
    {
        this->setError(QStringLiteral("Failed to create scan recording directory: ") + info.absolutePath());
        return false;
    }
    if (QFile::exists(finalPath))
    {
        this->setError(QStringLiteral("Scan recording file already exists: ") + finalPath);
        return false;
    }
    const QString partPath = finalPath + QStringLiteral(".part");

    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        if (this->running_.load() || this->active_.load())
            return false;
        this->queue_.clear();
        this->active_.store(true);
        this->stopRequested_.store(false);
        this->running_.store(true);
        this->accepting_.store(true);
        this->lastError_.clear();
        this->framesWritten_.store(0);
        this->payloadBytes_.store(0);
        this->droppedFrames_.store(0);
        this->finalizeFrames_ = 0;
        this->startedMs_ = QDateTime::currentMSecsSinceEpoch();
    }

    try
    {
        this->thread_ = std::thread([this, partPath, finalPath, metadata]()
                                    { this->loop(partPath, finalPath, metadata); });
    }
    catch (const std::exception &e)
    {
        {
            std::lock_guard<std::mutex> lock(this->mutex_);
            this->active_.store(false);
            this->running_.store(false);
            this->accepting_.store(false);
        }
        this->setError(QStringLiteral("Failed to start scan recording thread: ") + QString::fromUtf8(e.what()));
        return false;
    }
    return true;
}

void beamedge::client::ScanRecordingWriter::enqueue(const ScanFrame &frame)
{
    // Dedicated recording queue: never drop frames once recording started.
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (!this->active_.load())
        return;
    this->queue_.enqueue(frame);
    this->condition_.notify_one();
}

void beamedge::client::ScanRecordingWriter::requestStop()
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (!this->running_.load() && !this->active_.load())
        return;
    this->accepting_.store(false);
    this->finalizeFrames_ = this->framesWritten_.load() +
                            static_cast<quint64>(this->queue_.size());
    this->active_.store(false);
    this->stopRequested_.store(true);
    this->condition_.notify_all();
}

void beamedge::client::ScanRecordingWriter::wait()
{
    if (this->thread_.joinable())
        this->thread_.join();
    this->active_.store(false);
    this->running_.store(false);
    this->accepting_.store(false);
}

void beamedge::client::ScanRecordingWriter::stop()
{
    this->requestStop();
    this->wait();
}

bool beamedge::client::ScanRecordingWriter::isActive() const
{
    return this->active_.load();
}

bool beamedge::client::ScanRecordingWriter::isRunning() const
{
    return this->running_.load();
}

QString beamedge::client::ScanRecordingWriter::lastError() const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    return this->lastError_;
}

quint64 beamedge::client::ScanRecordingWriter::framesWritten() const
{
    return this->framesWritten_.load();
}

quint64 beamedge::client::ScanRecordingWriter::payloadBytes() const
{
    return this->payloadBytes_.load();
}

quint64 beamedge::client::ScanRecordingWriter::droppedFrames() const
{
    return this->droppedFrames_.load();
}

qint64 beamedge::client::ScanRecordingWriter::startedMs() const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    return this->startedMs_;
}

quint64 beamedge::client::ScanRecordingWriter::finalizeFrames() const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    return this->finalizeFrames_;
}

void beamedge::client::ScanRecordingWriter::setError(const QString &error)
{
    ErrorCallback callback;
    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        if (this->lastError_.isEmpty())
            this->lastError_ = error;
        callback = this->errorCallback_;
    }
    if (callback)
        callback(error);
}

void beamedge::client::ScanRecordingWriter::loop(const QString &partPath,
                                              const QString &finalPath,
                                              QJsonObject metadata)
{
    RecordingFile file;
    bool ok = file.open(partPath);
    if (!ok)
        this->setError(QStringLiteral("Failed to open scan recording file: ") + partPath);

    quint64 lastTimestampNs = 0;
    if (ok)
    {
        const QByteArray header = makeScanFileHeader(metadata);
        if (!file.write(header))
        {
            this->setError(QStringLiteral("Failed to write scan recording file header"));
            ok = false;
        }
    }

    while (ok)
    {
        ScanFrame frame;
        bool has_frame = false;
        {
            std::unique_lock<std::mutex> lock(this->mutex_);
            this->condition_.wait(lock, [this]()
                                  { return !this->active_.load() || !this->queue_.isEmpty(); });
            if (!this->active_.load() && this->queue_.isEmpty())
                break;
            if (!this->queue_.isEmpty())
            {
                frame = this->queue_.dequeue();
                has_frame = true;
            }
        }
        if (!has_frame)
            continue;

        const QByteArray record = makeScanRecord(frame);
        if (!file.write(record))
        {
            this->setError(QStringLiteral("Failed to write scan record"));
            ok = false;
            break;
        }
        lastTimestampNs = frame.timestampNs;
        this->framesWritten_.fetch_add(1);
        this->payloadBytes_.fetch_add(
            static_cast<quint64>(frame.values.size() * sizeof(qint32)));
    }

    if (ok)
    {
        const quint64 frames = this->framesWritten_.load();
        const quint64 bytes = this->payloadBytes_.load();
        if (lastTimestampNs == 0)
        {
            const auto now = std::chrono::system_clock::now().time_since_epoch();
            lastTimestampNs = static_cast<quint64>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
        }
        const QByteArray footer = makeScanFooter(frames, bytes, lastTimestampNs);
        if (!file.write(footer))
        {
            this->setError(QStringLiteral("Failed to write scan recording file trailer"));
            ok = false;
        }
    }

    if (file.isOpen())
    {
        file.flush();
        file.close();
    }
    if (ok)
    {
        if (!RecordingFile::replaceFile(partPath, finalPath))
            this->setError(QStringLiteral("Failed to finalize scan recording file: ") + finalPath);
    }

    this->active_.store(false);
    this->running_.store(false);
    this->accepting_.store(false);
    this->condition_.notify_all();
}
