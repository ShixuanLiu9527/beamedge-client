#ifndef BEAMEDGE_CLIENT_AUDIO_PLAYBACK_H
#define BEAMEDGE_CLIENT_AUDIO_PLAYBACK_H

#include <atomic>
#include <QObject>
#include <QString>

class QThread;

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
         * using op-amp gain and 1 kHz sensitivity, band-limited to the recorded
         * passband, and resampled to the output device format while preserving
         * the source sample rate's timing.
         *
         * Audio decoding and QAudioSink run on a dedicated worker thread so GUI
         * repainting cannot starve the audio device.
         */
        class PlaybackAudioPlayer : public QObject
        {
            Q_OBJECT

        public:
            explicit PlaybackAudioPlayer(QObject *parent = nullptr);
            ~PlaybackAudioPlayer() override;

            bool start(const WaveformBuffer *buffer, double sourceRateHz,
                       qint64 startSample, qint64 endSample,
                       double opAmpGain, double sensitivityDb,
                       double lowerFrequencyHz = 0.0,
                       double upperFrequencyHz = 0.0);
            void stop();

            bool isActive() const;
            void setVolume(double volume);
            double outputSampleRateHz() const { return this->output_rate_hz_; }
            const QString &errorString() const { return this->error_; }

        private:
            class Worker;
            QThread *thread_ = nullptr;
            Worker *worker_ = nullptr;
            double output_rate_hz_ = 0.0;
            double volume_ = 1.0;
            QString error_;
            std::atomic<bool> active_{false};
        };
    }
}

#endif
