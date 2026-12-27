#include "record/recording_writer.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include "record/recording_file.h"
#include "record/ebf_format.h"

beamedge::client::RecordingWriter::RecordingWriter() = default;

beamedge::client::RecordingWriter::~RecordingWriter()
{
    this->stop();
}

void beamedge::client::RecordingWriter::setErrorCallback(ErrorCallback callback)
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->errorCallback_ = std::move(callback);
}

bool beamedge::client::RecordingWriter::start(const QString &path, const QJsonObject &metadata,
                                           int queueFrames, int bitsPerSample)
{
    const int bits = bitsPerSample == 32 ? 32 : 16;
    Q_UNUSED(queueFrames);
    if (path.trimmed().isEmpty())
    {
        this->setError(QStringLiteral("Recording path is empty"));
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        if (this->running_.load())
        {
            this->lastError_ = QStringLiteral("Previous recording is still saving in background; please wait");
            return false;
        }
    }
    if (this->thread_.joinable())
        this->thread_.join();

    QString finalPath = path;
    if (!finalPath.endsWith(QStringLiteral(".ebf"), Qt::CaseInsensitive))
        finalPath += QStringLiteral(".ebf");
    const QFileInfo info(finalPath);
    if (!QDir().mkpath(info.absolutePath()))
    {
        this->setError(QStringLiteral("Failed to create recording directory: ") + info.absolutePath());
        return false;
    }
    if (QFile::exists(finalPath))
    {
        this->setError(QStringLiteral("Recording file already exists: ") + finalPath);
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
        this->thread_ = std::thread([this, partPath, finalPath, metadata, bits]()
                                    { this->loop(partPath, finalPath, metadata, bits); });
    }
    catch (const std::exception &e)
    {
        {
            std::lock_guard<std::mutex> lock(this->mutex_);
            this->active_.store(false);
            this->running_.store(false);
            this->accepting_.store(false);
        }
        this->setError(QStringLiteral("Failed to start recording thread: ") + QString::fromUtf8(e.what()));
        return false;
    }
    return true;
}

void beamedge::client::RecordingWriter::enqueue(const BeamFrame &frame)
{
    // Dedicated recording queue: never drop frames once recording started.
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (!this->active_.load())
        return;
    this->queue_.enqueue(frame);
    this->condition_.notify_one();
}

void beamedge::client::RecordingWriter::requestStop()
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

void beamedge::client::RecordingWriter::wait()
{
    if (this->thread_.joinable())
        this->thread_.join();
    this->active_.store(false);
    this->running_.store(false);
    this->accepting_.store(false);
}

void beamedge::client::RecordingWriter::stop()
{
    this->requestStop();
    this->wait();
}

bool beamedge::client::RecordingWriter::isActive() const
{
    return this->active_.load();
}

bool beamedge::client::RecordingWriter::isRunning() const
{
    return this->running_.load();
}

QString beamedge::client::RecordingWriter::lastError() const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    return this->lastError_;
}

quint64 beamedge::client::RecordingWriter::framesWritten() const
{
    return this->framesWritten_.load();
}

quint64 beamedge::client::RecordingWriter::payloadBytes() const
{
    return this->payloadBytes_.load();
}

quint64 beamedge::client::RecordingWriter::droppedFrames() const
{
    return this->droppedFrames_.load();
}

qint64 beamedge::client::RecordingWriter::startedMs() const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    return this->startedMs_;
}

quint64 beamedge::client::RecordingWriter::finalizeFrames() const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    return this->finalizeFrames_;
}

void beamedge::client::RecordingWriter::setError(const QString &error)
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

void beamedge::client::RecordingWriter::loop(const QString &partPath, const QString &finalPath,
                                          QJsonObject metadata, int bitsPerSample)
{
    const int bits = bitsPerSample == 32 ? 32 : 16;
    RecordingFile file;
    bool ok = file.open(partPath);
    if (!ok)
    {
        this->setError(QStringLiteral("Failed to open recording file: ") + partPath);
    }

    quint64 lastTimestampNs = 0;
    qint32 global_min = 0;
    qint32 global_max = 0;
    bool has_samples = false;
    if (ok)
    {
        const QByteArray header = makeEbfFileHeader(metadata, bits);
        if (!file.write(header))
        {
            this->setError(QStringLiteral("Failed to write recording file header"));
            ok = false;
        }
    }

    while (ok)
    {
        BeamFrame frame;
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

        EbfRecordInfo record_info;
        const QByteArray record = makeEbfRecord(frame, bits, &record_info);
        if (!file.write(record))
        {
            this->setError(QStringLiteral("Failed to write recording frame"));
            ok = false;
            break;
        }
        lastTimestampNs = frame.timestampNs;
        if (!frame.samples.isEmpty())
        {
            if (!has_samples)
            {
                global_min = record_info.minSample;
                global_max = record_info.maxSample;
                has_samples = true;
            }
            else
            {
                global_min = std::min(global_min, record_info.minSample);
                global_max = std::max(global_max, record_info.maxSample);
            }
        }
        this->framesWritten_.fetch_add(1);
        this->payloadBytes_.fetch_add(
            static_cast<quint64>(frame.samples.size() * (bits / 8)));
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
        const qint64 global_max_abs = std::max<qint64>(
            std::llabs(static_cast<qint64>(global_min)),
            std::llabs(static_cast<qint64>(global_max)));
        const float global_scale =
            (bits == 16 && global_max_abs > 0)
                ? static_cast<float>(static_cast<double>(global_max_abs) / 32767.0)
                : 0.0f;
        const QByteArray footer = makeEbfFooter(frames, bytes, lastTimestampNs,
                                                global_min, global_max, global_scale);
        if (!file.write(footer))
        {
            this->setError(QStringLiteral("Failed to write recording file trailer"));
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
            this->setError(QStringLiteral("Failed to finalize recording file: ") + finalPath);
    }

    this->active_.store(false);
    this->running_.store(false);
    this->accepting_.store(false);
    this->condition_.notify_all();
}
