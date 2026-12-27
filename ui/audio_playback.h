#ifndef BEAMEDGE_CLIENT_AUDIO_PLAYBACK_H
#define BEAMEDGE_CLIENT_AUDIO_PLAYBACK_H

#include <QObject>
#include <QString>

class QAudioSink;
class QIODevice;

namespace beamedge
{
    namespace client
    {
        class WaveformBuffer;

        /**
         * @brief Plays a range of a playback WaveformBuffer through the default audio device.
         *
         * Samples in WaveformBuffer are Q16.16 BF outputs in volts at the ADC
         * measurement point. They are converted to microphone sound pressure
         * using op-amp gain and 1 kHz sensitivity, then resampled to the output
         * device format while preserving the source sample rate's timing.
         */
        class PlaybackAudioPlayer : public QObject
        {
            Q_OBJECT

        public:
            explicit PlaybackAudioPlayer(QObject *parent = nullptr);
            ~PlaybackAudioPlayer() override;

            bool start(const WaveformBuffer *buffer, double sourceRateHz,
                       qint64 startSample, qint64 endSample,
                       double opAmpGain, double sensitivityDb);
            void stop();

            bool isActive() const;
            void setVolume(double volume);
            double outputSampleRateHz() const { return this->output_rate_hz_; }
            const QString &errorString() const { return this->error_; }

        private:
            QAudioSink *sink_ = nullptr;
            QIODevice *source_ = nullptr;
            double output_rate_hz_ = 0.0;
            double volume_ = 1.0;
            QString error_;
        };
    }
}

#endif
