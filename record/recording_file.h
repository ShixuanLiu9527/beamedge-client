#ifndef BEAMEDGE_CLIENT_RECORDING_FILE_H
#define BEAMEDGE_CLIENT_RECORDING_FILE_H

#include <algorithm>
#include <cstdio>
#include <QByteArray>
#include <QString>
#include <QtGlobal>

namespace beamedge
{
    namespace client
    {
        /**
         * @brief Minimal binary file writer used by recording worker threads.
         *
         * Recording writers run in std::thread. Constructing a QFile (a QObject)
         * in such a thread creates Qt thread-local data, whose MinGW cleanup can
         * crash when the thread exits. This helper only uses the C runtime, so
         * the worker thread never touches QObject or Qt thread storage.
         */
        class RecordingFile
        {
        public:
            RecordingFile() = default;
            ~RecordingFile() { this->close(); }

            RecordingFile(const RecordingFile &) = delete;
            RecordingFile &operator=(const RecordingFile &) = delete;

            bool open(const QString &path)
            {
                this->close();
#ifdef Q_OS_WIN
                this->file_ = _wfopen(
                    reinterpret_cast<const wchar_t *>(path.utf16()), L"wb");
#else
                this->file_ = std::fopen(path.toLocal8Bit().constData(), "wb");
#endif
                return this->file_ != nullptr;
            }

            bool isOpen() const { return this->file_ != nullptr; }

            bool write(const QByteArray &data)
            {
                return this->write(data.constData(), data.size());
            }

            bool write(const char *data, qint64 size)
            {
                if (this->file_ == nullptr || data == nullptr || size < 0)
                    return false;
                qint64 written = 0;
                while (written < size)
                {
                    const size_t chunk = static_cast<size_t>(
                        std::min<qint64>(size - written, 1 << 20));
                    const size_t count =
                        std::fwrite(data + written, 1, chunk, this->file_);
                    if (count == 0)
                        return false;
                    written += static_cast<qint64>(count);
                }
                return true;
            }

            void flush()
            {
                if (this->file_ != nullptr)
                    std::fflush(this->file_);
            }

            void close()
            {
                if (this->file_ != nullptr)
                {
                    std::fclose(this->file_);
                    this->file_ = nullptr;
                }
            }

            /** Replace `target` with `source`, both as UTF-16 paths on Windows. */
            static bool replaceFile(const QString &source, const QString &target)
            {
#ifdef Q_OS_WIN
                const auto *source_path =
                    reinterpret_cast<const wchar_t *>(source.utf16());
                const auto *target_path =
                    reinterpret_cast<const wchar_t *>(target.utf16());
                _wremove(target_path);
                return _wrename(source_path, target_path) == 0;
#else
                std::remove(target.toLocal8Bit().constData());
                return std::rename(source.toLocal8Bit().constData(),
                                   target.toLocal8Bit().constData()) == 0;
#endif
            }

        private:
            std::FILE *file_ = nullptr;
        };
    }
}

#endif
