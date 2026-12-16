#ifndef BEAMEDGE_CLIENT_FIBONACCI_H
#define BEAMEDGE_CLIENT_FIBONACCI_H

#include <QVector>

namespace beamedge
{
    namespace client
    {
        struct GridPoint
        {
            double alt = 0.0;
            double az = 0.0;
        };

        /**
         * @brief Same Fibonacci hemisphere grid as beamedge-server.
         */
        QVector<GridPoint> fibonacciGrid(int pointsHalf, double altMinDeg);
    }
}

#endif
