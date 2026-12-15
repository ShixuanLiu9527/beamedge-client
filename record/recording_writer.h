#ifndef BEAMEDGE_CLIENT_RECORDING_WRITER_H
#define BEAMEDGE_CLIENT_RECORDING_WRITER_H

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
         * @brief Writes BF frames to a self-describing .ebf file from a worker thread.
         */
        class RecordingWriter
        {
        public:
            using ErrorCallback = std::function<void(const QString &)>;

            RecordingWriter();
            ~RecordingWriter();

            RecordingWriter(const RecordingWriter &) = delete;
            RecordingWriter &operator=(const RecordingWriter &) = delete;

            void setErrorCallback(ErrorCallback callback);

            bool start(const QString &path, const QJsonObject &metadata,
                       int queueFrames = 512, int bitsPerSample = 16);
            void enqueue(const BeamFrame &frame);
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
            void loop(const QString &partPath, const QString &finalPath,
                      QJsonObject metadata, int bitsPerSample);
            void setError(const QString &error);

            mutable std::mutex mutex_;
            std::condition_variable condition_;
            std::thread thread_;
            QQueue<BeamFrame> queue_;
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
