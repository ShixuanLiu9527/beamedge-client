#include "core/audio_calibration.h"

#include <algorithm>
#include <cmath>
#include <limits>

double beamedge::client::SoundPressurePaFromAdcVoltage(double voltage, double opAmpGain,
                                                      double sensitivityDb)
{
    if (!std::isfinite(voltage) || !std::isfinite(opAmpGain) ||
        !std::isfinite(sensitivityDb) || opAmpGain <= 0.0)
        return 0.0;
    const double micSensitivity = std::pow(10.0, sensitivityDb / 20.0);
    const double totalGain = opAmpGain * micSensitivity;
    if (!(totalGain > 0.0) || !std::isfinite(totalGain))
        return 0.0;
    return voltage / totalGain;
}

double beamedge::client::AudioPcmFromAdcVoltage(double voltage, double opAmpGain,
                                                double sensitivityDb)
{
    const double pressure = SoundPressurePaFromAdcVoltage(voltage, opAmpGain, sensitivityDb);
    const double pcm = pressure / kAudioFullScalePressurePeakPa;
    if (!std::isfinite(pcm))
        return 0.0;
    return std::clamp(pcm, -1.0, 1.0);
}

double beamedge::client::EstimateSplDbFromVoltageSamples(const QVector<float> &voltageSamples,
                                                         double opAmpGain,
                                                         double sensitivityDb)
{
    if (voltageSamples.isEmpty() || !std::isfinite(opAmpGain) ||
        !std::isfinite(sensitivityDb) || opAmpGain <= 0.0)
        return -std::numeric_limits<double>::infinity();
    double mean = 0.0;
    for (float value : voltageSamples)
    {
        if (!std::isfinite(value))
            return -std::numeric_limits<double>::infinity();
        mean += static_cast<double>(value);
    }
    mean /= static_cast<double>(voltageSamples.size());
    double sum_squares = 0.0;
    for (float value : voltageSamples)
    {
        const double ac = static_cast<double>(value) - mean;
        sum_squares += ac * ac;
    }
    const double rms_voltage = std::sqrt(sum_squares / static_cast<double>(voltageSamples.size()));
    if (!(rms_voltage > 0.0) || !std::isfinite(rms_voltage))
        return -std::numeric_limits<double>::infinity();
    const double rms_pressure = SoundPressurePaFromAdcVoltage(
        rms_voltage, opAmpGain, sensitivityDb);
    if (!(rms_pressure > 0.0) || !std::isfinite(rms_pressure))
        return -std::numeric_limits<double>::infinity();
    return 20.0 * std::log10(rms_pressure / kSplReferencePa);
}
