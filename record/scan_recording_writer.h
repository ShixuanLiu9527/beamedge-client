#ifndef BEAMEDGE_CLIENT_SCAN_RECORDING_WRITER_H
#define BEAMEDGE_CLIENT_SCAN_RECORDING_WRITER_H

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <QJsonObject>
#include <QQueue>
#include <QString>
#include "core/beam_frame.h"

namespace beamedge
{
    namespace client
    {
        /**
         * @brief Writes spatial-scan power frames to a self-describing .escn file.
         *
         * Only dB SPL is stored, as int32 milli-dB. Sound pressure is derived on display.
         */
        class ScanRecordingWriter
        {
        public:
            using ErrorCallback = std::function<void(const QString &)>;

            ScanRecordingWriter();
            ~ScanRecordingWriter();

            ScanRecordingWriter(const ScanRecordingWriter &) = delete;
            ScanRecordingWriter &operator=(const ScanRecordingWriter &) = delete;

            void setErrorCallback(ErrorCallback callback);

            bool start(const QString &path, const QJsonObject &metadata, int queueFrames = 64);
            void enqueue(const ScanFrame &frame);
            void stop();

            /** Ask the writer thread to drain and finalize without joining it. */
            void requestStop();
            /** Join a finished writer thread. Returns only after the thread ends. */
            void wait();
            bool isActive() const;
            bool isRunning() const;
            /** True while the writer accepts frames without blocking the caller. */
            bool acceptsFrames() const { return this->accepting_.load(); }
            QString lastError() const;
            quint64 framesWritten() const;
            quint64 payloadBytes() const;
            quint64 droppedFrames() const;
            qint64 startedMs() const;
            /** Frames still queued when requestStop() last ran. */
            quint64 finalizeFrames() const;

        private:
            void loop(const QString &partPath, const QString &finalPath, QJsonObject metadata);
            void setError(const QString &error);

            mutable std::mutex mutex_;
            std::condition_variable condition_;
            std::thread thread_;
            QQueue<ScanFrame> queue_;
            std::atomic<bool> active_{false};
            std::atomic<bool> stopRequested_{false};
            std::atomic<bool> running_{false};
            std::atomic<bool> accepting_{false};
            QString lastError_;
            std::atomic<quint64> framesWritten_{0};
            std::atomic<quint64> payloadBytes_{0};
            std::atomic<quint64> droppedFrames_{0};
            quint64 finalizeFrames_ = 0;
            qint64 startedMs_ = 0;
            ErrorCallback errorCallback_;
        };
    }
}

#endif
