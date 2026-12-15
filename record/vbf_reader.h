#ifndef BEAMEDGE_CLIENT_VBF_READER_H
#define BEAMEDGE_CLIENT_VBF_READER_H

#include <QFile>
#include <QJsonObject>
#include <QString>
#include "core/beam_frame.h"
#include "record/vbf_format.h"

namespace beamedge
{
    namespace client
    {
        struct VbfStatistics
        {
            quint64 frameCount = 0;
            quint64 sampleCount = 0;
            quint64 payloadBytes = 0;
            bool hasFooter = false;
            bool truncated = false;
            int bitsPerSample = 32;
            bool hasQuantizationStats = false;
            qint32 minSample = 0;
            qint32 maxSample = 0;
            double quantizationScale = 0.0;
        };

        /**
         * @brief Sequential reader for self-describing .ebf recordings.
         *
         * A truncated final record (for example an unfinished .ebf.part) is treated
         * as the end of the file; statistics().truncated reports that case.
         */
        class VbfReader
        {
        public:
            enum class Result
            {
                Frame,
                End,
                Error
            };

            VbfReader() = default;
            ~VbfReader();

            VbfReader(const VbfReader &) = delete;
            VbfReader &operator=(const VbfReader &) = delete;

            bool open(const QString &path, QString *error = nullptr);
            void close();

            bool isOpen() const { return this->open_; }
            quint16 version() const { return this->version_; }
            int bitsPerSample() const { return this->bitsPerSample_; }
            const QJsonObject &metadata() const { return this->metadata_; }
            const QString &path() const { return this->path_; }
            qint64 fileSize() const { return this->fileSize_; }
            qint64 position() const;
            const VbfStatistics &statistics() const { return this->statistics_; }

            Result next(BeamFrame *frame, QString *error = nullptr);

        private:
            QFile file_;
            QJsonObject metadata_;
            QString path_;
            qint64 fileSize_ = 0;
            quint16 version_ = VBF_FILE_VERSION;
            int bitsPerSample_ = 32;
            bool open_ = false;
            bool ended_ = false;
            VbfStatistics statistics_;
        };
    }
}

#endif
