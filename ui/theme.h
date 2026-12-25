#ifndef BEAMEDGE_CLIENT_THEME_H
#define BEAMEDGE_CLIENT_THEME_H

#include <QString>

namespace beamedge
{
    namespace client
    {
        QString appStyleSheet(bool dark);
        bool darkTheme();
        void applyUiFont();
    }
}

#endif
