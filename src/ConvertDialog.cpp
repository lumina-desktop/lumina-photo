//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#include "ConvertDialog.h"

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageWriter>
#include <QPushButton>

ConvertDialog::ConvertDialog (const QString &source, QWidget *parent) : QDialog (parent), sourcePath (source)
{
    setWindowTitle (tr ("Convert"));

    // The common formats first, then everything else the installed Qt plugins can write.
    // Formats that are only another spelling of one already listed are left out.
    formatBox = new QComboBox (this);
    QStringList formats = { "jpg", "png", "webp" };
    const QStringList skipped = { "jpeg", "jfif", "jpe", "tif", "cur", "pbm", "pgm", "ppm", "xbm", "xpm" };
    const QList<QByteArray> writable = QImageWriter::supportedImageFormats ();
    for (const QByteArray &format : writable)
    {
        const QString name = QString::fromLatin1 (format);
        if (!formats.contains (name) && !skipped.contains (name)) { formats << name; }
    }
    const QString sourceSuffix = QFileInfo (sourcePath).suffix ().toLower ();
    for (const QString &format : formats)
    {
        if (writable.contains (format.toLatin1 ())) { formatBox->addItem (format); }
    }
    // Start with a format other than the one the file already has
    const int firstOther = (sourceSuffix == "jpg" || sourceSuffix == "jpeg") ? formatBox->findText ("png") : formatBox->findText ("jpg");
    formatBox->setCurrentIndex (qMax (0, firstOther));

    qualitySlider = new QSlider (Qt::Horizontal, this);
    qualitySlider->setRange (1, 100);
    qualitySlider->setValue (90);
    qualityLabel = new QLabel (this);
    QHBoxLayout *qualityLayout = new QHBoxLayout ();
    qualityLayout->addWidget (qualitySlider);
    qualityLayout->addWidget (qualityLabel);

    pathEdit = new QLineEdit (this);
    pathEdit->setMinimumWidth (400);
    QPushButton *browseButton = new QPushButton (tr ("Browse..."), this);
    QHBoxLayout *pathLayout = new QHBoxLayout ();
    pathLayout->addWidget (pathEdit);
    pathLayout->addWidget (browseButton);

    QDialogButtonBox *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button (QDialogButtonBox::Ok)->setText (tr ("Convert"));

    QFormLayout *form = new QFormLayout (this);
    form->addRow (tr ("Format:"), formatBox);
    form->addRow (tr ("Quality:"), qualityLayout);
    form->addRow (tr ("Save as:"), pathLayout);
    form->addRow (buttons);

    connect (formatBox, &QComboBox::currentTextChanged, this, &ConvertDialog::formatChanged);
    connect (qualitySlider, &QSlider::valueChanged, this, [this] (int value) { qualityLabel->setText (QString::number (value)); });
    connect (browseButton, &QPushButton::clicked, this, &ConvertDialog::browse);
    connect (buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    qualityLabel->setText (QString::number (qualitySlider->value ()));
    formatChanged ();
}

void ConvertDialog::formatChanged ()
{
    const QString format = formatBox->currentText ();
    // Only these formats have a quality setting that matters
    const bool hasQuality = (format == "jpg" || format == "webp");
    qualitySlider->setEnabled (hasQuality);
    qualityLabel->setEnabled (hasQuality);

    // Same directory and name as the source, with the new extension
    const QFileInfo sourceInfo (sourcePath);
    pathEdit->setText (sourceInfo.absolutePath () + "/" + sourceInfo.completeBaseName () + "." + format);
}

void ConvertDialog::browse ()
{
    // The overwrite question is asked once, by the caller, after the dialog is accepted
    const QString chosenPath = QFileDialog::getSaveFileName (this, tr ("Save as"), pathEdit->text (), QString (), nullptr,
                                                             QFileDialog::DontConfirmOverwrite);
    if (!chosenPath.isEmpty ()) { pathEdit->setText (chosenPath); }
}

QString ConvertDialog::targetPath () const
{
    return pathEdit->text ();
}

int ConvertDialog::quality () const
{
    return qualitySlider->isEnabled () ? qualitySlider->value () : -1;
}
