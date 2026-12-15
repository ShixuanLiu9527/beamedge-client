#ifndef BEAMEDGE_CLIENT_ALGORITHM_VALUES_H
#define BEAMEDGE_CLIENT_ALGORITHM_VALUES_H

namespace beamedge
{
    namespace client
    {
        struct AlgorithmValues
        {
            double samplingFrequency = 10000.0;
            double waveVelocity = 346.0;
            double lowerFrequency = 500.0;
            double upperFrequency = 3000.0;
            double snapshotWindow = 200.0;
            double covarianceAverage = 0.8;
        };
    }
}

#endif
