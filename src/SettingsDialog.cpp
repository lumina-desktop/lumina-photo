//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#include "SettingsDialog.h"

#include <QColorDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QPixmap>

SettingsDialog::SettingsDialog (QSettings *appSettings, QWidget *parent) : QDialog (parent), settings (appSettings)
{
    setWindowTitle (tr ("Settings"));

    themeColorBox = new QCheckBox (tr ("Use theme color"), this);
    colorButton = new QPushButton (tr ("Choose..."), this);
    filmstripBox = new QComboBox (this);
    filmstripBox->addItem (tr ("Bottom"), "bottom");
    filmstripBox->addItem (tr ("Top"), "top");
    intervalBox = new QSpinBox (this);
    intervalBox->setRange (1, 3600);
    intervalBox->setSuffix (tr (" s"));
    swapWheelBox = new QCheckBox (tr ("Alt is the fine zoom, Ctrl changes the image"), this);
    swapWheelBox->setToolTip (tr ("Default: Ctrl and the wheel is the fine zoom, Alt and the wheel changes the image"));

    QDialogButtonBox *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);

    QFormLayout *form = new QFormLayout (this);
    form->addRow (tr ("Background color:"), themeColorBox);
    form->addRow (QString (), colorButton);
    form->addRow (tr ("Filmstrip position:"), filmstripBox);
    form->addRow (tr ("Slideshow interval:"), intervalBox);
    form->addRow (tr ("Swap wheel keys:"), swapWheelBox);
    form->addRow (buttons);

    // Current values
    const QString colorName = settings->value ("background-color").toString ();
    backgroundColor = colorName.isEmpty () ? QColor (Qt::black) : QColor (colorName);
    themeColorBox->setChecked (colorName.isEmpty ());
    const int positionIndex = filmstripBox->findData (settings->value ("filmstrip-position", "bottom").toString ());
    filmstripBox->setCurrentIndex (positionIndex < 0 ? 0 : positionIndex);
    intervalBox->setValue (settings->value ("slideshow-interval", 1).toInt ());
    swapWheelBox->setChecked (settings->value ("swap-wheel-modifiers", false).toBool ());
    updateColorButton ();

    connect (themeColorBox, &QCheckBox::toggled, this, &SettingsDialog::updateColorButton);
    connect (colorButton, &QPushButton::clicked, this, &SettingsDialog::chooseColor);
    connect (buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
}

void SettingsDialog::chooseColor ()
{
    const QColor chosenColor = QColorDialog::getColor (backgroundColor, this, tr ("Background color"));
    if (chosenColor.isValid ())
    {
        backgroundColor = chosenColor;
        updateColorButton ();
    }
}

void SettingsDialog::updateColorButton ()
{
    colorButton->setEnabled (!themeColorBox->isChecked ());
    QPixmap swatch (16, 16);
    swatch.fill (backgroundColor);
    colorButton->setIcon (QIcon (swatch));
}

void SettingsDialog::accept ()
{
    if (themeColorBox->isChecked ())
    {
        settings->remove ("background-color");
    }
    else
    {
        settings->setValue ("background-color", backgroundColor.name ());
    }
    settings->setValue ("filmstrip-position", filmstripBox->currentData ().toString ());
    settings->setValue ("slideshow-interval", intervalBox->value ());
    settings->setValue ("swap-wheel-modifiers", swapWheelBox->isChecked ());
    QDialog::accept ();
}
