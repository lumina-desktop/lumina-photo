//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#ifndef _LUMINA_PHOTO_SETTINGS_DIALOG_H
#define _LUMINA_PHOTO_SETTINGS_DIALOG_H

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDialog>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>

// Settings keys used by the application:
//   background-color     color name, key absent means "use the theme color"
//   filmstrip-position   "bottom" or "top"
//   slideshow-interval   seconds between slideshow images
//   swap-wheel-modifiers false: Ctrl and wheel is the fine zoom, Alt and wheel changes the image
//                        true: Alt and wheel is the fine zoom, Ctrl and wheel changes the image
//   last-adjustments     text of the edit panel values that were saved most recently (not in this dialog)
class SettingsDialog : public QDialog
{
    Q_OBJECT
    public:
    SettingsDialog (QSettings *settings, QWidget *parent = nullptr);

    public slots:
    void accept () override; // writes the values to the settings

    private slots:
    void chooseColor ();
    void updateColorButton ();

    private:
    QSettings *settings;
    QColor backgroundColor;

    QCheckBox *themeColorBox;
    QPushButton *colorButton;
    QComboBox *filmstripBox;
    QSpinBox *intervalBox;
    QCheckBox *swapWheelBox;
};

#endif
