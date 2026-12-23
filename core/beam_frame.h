#ifndef BEAMEDGE_CLIENT_BEAM_FRAME_H
#define BEAMEDGE_CLIENT_BEAM_FRAME_H

#include <cmath>
#include <QtGlobal>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace beamedge
{
    namespace client
    {
        struct BeamFrame
        {
            quint32 sequence = 0;
            quint64 timestampNs = 0;
            quint32 sampleRateMilliHz = 0;
            /* Reserved recording fields; inference results are delivered via INFERENCE_DATA. */
            qint32 inferenceIdentity = -1;
            bool inferenceValid = false;
            QVector<qint32> samples; /* raw Q16.16 */
            qint64 arrivalMs = 0;

            double sampleRateHz() const { return static_cast<double>(this->sampleRateMilliHz) / 1000.0; }
            int sampleCount() const { return this->samples.size(); }
        };

        struct InferenceFrame
        {
            quint64 sequence = 0;
            quint64 timestampNs = 0;
            QVector<qint32> values; /* raw Q31 tensor, value = raw / 2^31 */
            qint64 arrivalMs = 0;

            bool empty() const { return this->values.isEmpty(); }
        };

        struct ScanFrame
        {
            quint32 sequence = 0;
            quint64 timestampNs = 0;
            quint32 pointsHalf = 0;
            quint32 dataPoints = 0;
            quint32 sampleRateMilliHz = 0;
            double altMinDeg = 0.0;
            double minPowerDb = 0.0;
            double maxPowerDb = 0.0;
            QVector<quint16> values;
            qint64 arrivalMs = 0;

            double sampleRateHz() const { return static_cast<double>(this->sampleRateMilliHz) / 1000.0; }

            /** Server scan values are min/max-normalized; map one value to band-limited dB SPL. */
            double splDbAt(int index) const
            {
                if (index < 0 || index >= this->values.size())
                    return 0.0;
                const double normalized = static_cast<double>(this->values[index]) / 65535.0;
                return this->minPowerDb + normalized * (this->maxPowerDb - this->minPowerDb);
            }

            /** Linear RMS sound pressure in Pa recovered from dB SPL (p0 = 20 uPa). */
            double soundPressurePaAt(int index) const
            {
                constexpr double referencePressurePa = 20e-6;
                return referencePressurePa * std::pow(10.0, this->splDbAt(index) / 20.0);
            }
        };

        struct ControlResponse
        {
            quint32 requestId = 0;
            QString cmd;
            bool ok = false;
            int error = 0;
            QString info;
            QJsonObject params;
        };
    }
}

Q_DECLARE_METATYPE(beamedge::client::BeamFrame)
Q_DECLARE_METATYPE(beamedge::client::InferenceFrame)
Q_DECLARE_METATYPE(beamedge::client::ScanFrame)

#endif
