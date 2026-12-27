#ifndef BEAMEDGE_CLIENT_AUDIO_CALIBRATION_H
#define BEAMEDGE_CLIENT_AUDIO_CALIBRATION_H

#include <QtGlobal>
#include <QVector>

namespace beamedge
{
    namespace client
    {
        /**
         * Peak digital audio full scale corresponds to 0.05 Pa, about 68 dB SPL
         * peak (20e-6 Pa reference), so quiet recordings remain audible. The audio
         * player also scales down a playback segment whose peak exceeds 98% of full
         * scale to avoid clipping.
         */
        constexpr double kAudioFullScalePressurePeakPa = 0.05;
        constexpr double kSplReferencePa = 20e-6;

        /**
         * Convert one BF ADC-output sample (Q16.16 real value, volts at the ADC
         * measurement point) to microphone sound pressure in Pa.
         *
         * pressure = voltage / (op_amp_gain * 10^(sensitivity_db / 20))
         */
        double SoundPressurePaFromAdcVoltage(double voltage, double opAmpGain,
                                             double sensitivityDb);

        /** Convert one sample to normalized float PCM [-1, 1] using the fixed full-scale pressure. */
        double AudioPcmFromAdcVoltage(double voltage, double opAmpGain,
                                      double sensitivityDb);

        /** Estimate AC RMS dB SPL of a voltage sample block using the same calibration. */
        double EstimateSplDbFromVoltageSamples(const QVector<float> &voltageSamples,
                                               double opAmpGain, double sensitivityDb);
    }
}

#endif
