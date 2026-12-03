//===========================================
//  Lumina-DE source code
//  Copyright (c) 2016, Ken Moore
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#include <QApplication>
#include <QDebug>

#include <LUtils.h>
#include <LuminaThemes.h>

#include "mainUI.h"

int main (int argc, char *argv[])
{
    LTHEME::LoadCustomEnvSettings ();
    // Each start of the program opens its own window. LSingleApplication is not used,
    // because it sends the files of a second start to the window of the first start.
    QApplication a (argc, argv);
    LUtils::LoadTranslation (&a, "l-photo");
    // Now go ahead and setup the app
    QStringList args;
    for (int i = 1; i < argc; i++)
    {
        if (QString (argv[i]).startsWith ("--"))
        {
            args << QString (argv[i]);
        }
        else
        {
            args << LUtils::PathToAbsolute (QString (argv[i]));
        }
    }
    // Now start the window
    MainUI W;
    // The arguments are loaded before the window is shown.
    // Thus the window opens at the size of the image and does not change its size on screen.
    W.loadArguments (args);
    W.sizeToImage ();
    W.show ();
    return a.exec ();
}
