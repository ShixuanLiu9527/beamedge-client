#ifndef BEAMEDGE_CLIENT_ABOUT_DIALOG_H
#define BEAMEDGE_CLIENT_ABOUT_DIALOG_H

#include <QDialog>

namespace beamedge
{
    namespace client
    {
        class AboutDialog : public QDialog
        {
            Q_OBJECT

        public:
            explicit AboutDialog(QWidget *parent = nullptr);
        };
    }
}

#endif
