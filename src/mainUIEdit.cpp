//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
// The parts of MainUI that change images and write files: rotate, convert, crop.
#include "mainUI.h"
#include "ConvertDialog.h"
#include "JpegTransform.h"
#include "ui_mainUI.h"

#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSaveFile>
#include <QStatusBar>
#include <QtMath>

void MainUI::copyDroppedFiles (const QStringList &paths)
{
    if (!photoList->hasDirectory ())
    {
        statusBar ()->showMessage (tr ("No directory is open. The files were not copied."), 5000);
        return;
    }
    const QDir directory (photoList->directory ());
    QString firstCopy;
    int copied = 0;
    int failed = 0;
    for (const QString &path : paths)
    {
        const QFileInfo source (path);
        // Only image files are copied. A file that is already in the directory is not copied again.
        if (!source.isFile () || QImageReader::imageFormat (path).isEmpty ()) { continue; }
        if (source.absoluteDir () == directory) { continue; }

        // An existing file is never replaced. The copy gets a number after its name.
        QString targetName = source.fileName ();
        for (int number = 1; directory.exists (targetName); number++)
        {
            targetName = QString ("%1_%2.%3").arg (source.completeBaseName ()).arg (number).arg (source.suffix ());
        }
        // The data is copied to a hidden file and then renamed. A directory scan during
        // the copy thus does not find an incomplete image.
        const QString partPath = directory.filePath ("." + targetName + ".part");
        const QString targetPath = directory.filePath (targetName);
        if (QFile::copy (path, partPath) && QFile::rename (partPath, targetPath))
        {
            copied++;
            if (firstCopy.isEmpty ()) { firstCopy = targetPath; }
        }
        else
        {
            QFile::remove (partPath);
            failed++;
        }
    }

    if (copied > 0)
    {
        photoList->rescan ();
        photoList->setCurrentPath (firstCopy);
    }
    QString message = tr ("Copied %n file(s) to %1", "", copied).arg (QDir::toNativeSeparators (directory.path ()));
    if (failed > 0) { message += " " + tr ("%n file(s) could not be copied.", "", failed); }
    statusBar ()->showMessage (message, 5000);
}

QImage MainUI::displayedImage () const
{
    const QImage image = adjustmentsActive () ? applyAdjustments (actualImage, editPanel->adjustments ()) : actualImage;
    const int degrees = ui->photoView->rotation ();
    if (degrees == 0) { return image; }
    return image.transformed (QTransform ().rotate (degrees));
}

bool MainUI::writeImageFile (const QImage &image, const QString &target, int quality, QString *error)
{
    const QByteArray format = QFileInfo (target).suffix ().toLower ().toLatin1 ();
    QImage output = image;
    if ((format == "jpg" || format == "jpeg") && image.hasAlphaChannel ())
    {
        // jpg has no transparency. Without this, transparent areas would turn black.
        output = QImage (image.size (), QImage::Format_RGB32);
        output.fill (Qt::white);
        QPainter painter (&output);
        painter.drawImage (0, 0, image);
    }

    // QSaveFile writes a temporary file and renames it over the target on commit
    QSaveFile file (target);
    if (!file.open (QIODevice::WriteOnly))
    {
        *error = file.errorString ();
        return false;
    }
    QImageWriter writer (&file, format);
    if (quality >= 0) { writer.setQuality (quality); }
    if (!writer.write (output))
    {
        *error = writer.errorString ();
        file.cancelWriting ();
        return false;
    }
    if (!file.commit ())
    {
        *error = file.errorString ();
        return false;
    }
    return true;
}

bool MainUI::confirmOverwrite (const QString &target)
{
    if (!QFileInfo::exists (target)) { return true; }
    const QMessageBox::StandardButton answer = QMessageBox::question (
        this, tr ("Replace File"), tr ("%1 already exists. Replace it?").arg (QDir::toNativeSeparators (target)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    return answer == QMessageBox::Yes;
}

void MainUI::fileWritten (const QString &target)
{
    if (target == photoList->currentPath ())
    {
        // The shown file itself was replaced: load it again. This also resets the rotation.
        showCurrent (target);
        filmstrip->refreshThumbnail (target);
    }
    else if (photoList->hasDirectory ())
    {
        // A new file in the shown directory joins the list
        photoList->rescan ();
        filmstrip->refreshThumbnail (target);
    }
    statusBar ()->showMessage (tr ("Saved %1").arg (QDir::toNativeSeparators (target)), 5000);
}

// ==== CONVERT ====
void MainUI::convert ()
{
    const QString source = photoList->currentPath ();
    if (source.isEmpty () || actualImage.isNull ()) { return; }

    ConvertDialog dialog (source, this);
    if (dialog.exec () != QDialog::Accepted) { return; }
    const QString target = dialog.targetPath ();
    if (target.isEmpty () || !confirmOverwrite (target)) { return; }

    QString error;
    if (!writeImageFile (displayedImage (), target, dialog.quality (), &error))
    {
        QMessageBox::warning (this, tr ("Convert"), tr ("Cannot write %1: %2").arg (QDir::toNativeSeparators (target), error));
        return;
    }
    fileWritten (target);
}

// ==== ROTATION ====
void MainUI::rotateLeft ()
{
    ui->photoView->setRotation (ui->photoView->rotation () - 90);
}

void MainUI::rotateRight ()
{
    ui->photoView->setRotation (ui->photoView->rotation () + 90);
}

void MainUI::rotationChanged (int degrees)
{
    // Rotating changes the view only. Writing it to disk is this separate action.
    ui->action_Save_Rotation->setEnabled (degrees != 0 && !actualImage.isNull ());
    updateStatus ();
}

void MainUI::saveRotation ()
{
    const QString source = photoList->currentPath ();
    const int degrees = ui->photoView->rotation ();
    if (source.isEmpty () || actualImage.isNull () || degrees == 0) { return; }

    const bool isJpeg = (QImageReader::imageFormat (source) == "jpeg");

    // For a jpg the lossless rotation is tried first, so the dialog can say what will happen
    QByteArray losslessJpeg;
    bool isLossless = false;
    // The lossless rotation copies the data of the file. It cannot include the adjustments of the edit panel.
    if (isJpeg && !adjustmentsActive ())
    {
        QFile file (source);
        if (file.open (QIODevice::ReadOnly))
        {
            const QByteArray sourceData = file.readAll ();
            QImageReader reader (source);
            const JpegTransform::Operation operation = JpegTransform::combine (reader.transformation (), degrees);
            isLossless = JpegTransform::transformLossless (sourceData, operation, &losslessJpeg);
            if (isLossless) { JpegTransform::resetOrientation (&losslessJpeg); }
        }
    }

    QString note;
    if (isJpeg && isLossless)
    {
        note = tr ("The rotation is saved without any loss of quality.");
    }
    else if (isJpeg && adjustmentsActive ())
    {
        note = tr ("The adjustments of the edit panel are included. The image will be encoded again at high quality.");
    }
    else if (isJpeg)
    {
        note = tr ("The size of this image does not allow a lossless rotation. The image will be encoded again at high quality.");
    }

    const QString target = askSaveTarget (tr ("Save Rotation"), tr ("How should the rotated image be saved?"), note, source, "_rotated");
    if (target.isEmpty ()) { return; }

    QString error;
    if (!writeRotated (source, target, isLossless ? losslessJpeg : QByteArray (), &error))
    {
        QMessageBox::warning (this, tr ("Save Rotation"), tr ("Cannot write %1: %2").arg (QDir::toNativeSeparators (target), error));
        return;
    }
    fileWritten (target);
}

bool MainUI::writeRotated (const QString &source, const QString &target, const QByteArray &losslessJpeg, QString *error)
{
    const QString targetSuffix = QFileInfo (target).suffix ().toLower ();
    const bool jpegToJpeg = (QImageReader::imageFormat (source) == "jpeg") && (targetSuffix == "jpg" || targetSuffix == "jpeg");
    if (!jpegToJpeg || losslessJpeg.isEmpty ())
    {
        // Not a jpg, or no lossless rotation possible: write the rotated pixels
        return writeEditedImage (displayedImage (), source, target, error);
    }

    QSaveFile file (target);
    if (!file.open (QIODevice::WriteOnly) || file.write (losslessJpeg) != losslessJpeg.size () || !file.commit ())
    {
        *error = file.errorString ();
        return false;
    }
    return true;
}

bool MainUI::writeEditedImage (const QImage &image, const QString &source, const QString &target, QString *error)
{
    const QString targetSuffix = QFileInfo (target).suffix ().toLower ();
    const bool jpegToJpeg = (QImageReader::imageFormat (source) == "jpeg") && (targetSuffix == "jpg" || targetSuffix == "jpeg");
    if (!jpegToJpeg)
    {
        // png is lossless by nature. For webp, quality 100 selects lossless encoding.
        int quality = -1;
        if (targetSuffix == "webp") { quality = 100; }
        else if (targetSuffix == "jpg" || targetSuffix == "jpeg") { quality = 95; }
        return writeImageFile (image, target, quality, error);
    }

    // jpg to jpg: encode at high quality and carry the metadata over by hand,
    // because Qt writes a jpg without any EXIF data
    QByteArray jpegData;
    QBuffer buffer (&jpegData);
    buffer.open (QIODevice::WriteOnly);
    QImageWriter writer (&buffer, "jpeg");
    writer.setQuality (95);
    if (!writer.write (image))
    {
        *error = writer.errorString ();
        return false;
    }
    buffer.close ();

    QFile sourceFile (source);
    if (sourceFile.open (QIODevice::ReadOnly))
    {
        // The written pixels are already upright, so the copied orientation tag is set to normal
        QByteArray sourceData = sourceFile.readAll ();
        JpegTransform::resetOrientation (&sourceData);
        JpegTransform::insertExifSegment (&jpegData, JpegTransform::exifSegment (sourceData));
    }

    QSaveFile file (target);
    if (!file.open (QIODevice::WriteOnly) || file.write (jpegData) != jpegData.size () || !file.commit ())
    {
        *error = file.errorString ();
        return false;
    }
    return true;
}

QString MainUI::askSaveTarget (const QString &title, const QString &question, const QString &note,
                               const QString &source, const QString &nameSuffix)
{
    const QFileInfo sourceInfo (source);
    // A format that Qt cannot write (gif) can only be saved under another name and format
    const bool canWriteFormat = QImageWriter::supportedImageFormats ().contains (QImageReader::imageFormat (source));
    QString fullNote = note;
    if (!canWriteFormat)
    {
        fullNote = tr ("This file format cannot be written. The image can be saved in another format.");
    }

    const QString suggestedName = sourceInfo.completeBaseName () + nameSuffix + "." + sourceInfo.suffix ();
    QMessageBox box (this);
    box.setIcon (QMessageBox::Question);
    box.setWindowTitle (title);
    box.setText (question);
    box.setInformativeText (fullNote);
    QPushButton *overwriteButton = box.addButton (tr ("Overwrite Original"), QMessageBox::DestructiveRole);
    QPushButton *suggestedButton = box.addButton (tr ("Save as %1").arg (suggestedName), QMessageBox::AcceptRole);
    QPushButton *otherButton = box.addButton (tr ("Save as..."), QMessageBox::ActionRole);
    box.addButton (QMessageBox::Cancel);
    overwriteButton->setEnabled (canWriteFormat);
    suggestedButton->setEnabled (canWriteFormat);
    box.exec ();

    if (box.clickedButton () == overwriteButton)
    {
        return source;
    }
    if (box.clickedButton () == suggestedButton)
    {
        const QString target = sourceInfo.absolutePath () + "/" + suggestedName;
        return confirmOverwrite (target) ? target : QString ();
    }
    if (box.clickedButton () == otherButton)
    {
        // The file dialog asks before it replaces an existing file
        const QString startName = canWriteFormat ? suggestedName : sourceInfo.completeBaseName () + nameSuffix + ".png";
        return QFileDialog::getSaveFileName (this, title, sourceInfo.absolutePath () + "/" + startName);
    }
    return QString ();
}

// ==== CROP ====
// The crop mode "1:1" has an aspect ratio but no resolution. The cropped pixels are not scaled.
static const QSize squareRatio (1, 1);

void MainUI::setupCropBar ()
{
    cropBar = new QToolBar (tr ("Crop"), this);
    cropBar->setObjectName ("cropBar");
    cropBar->setMovable (false);
    cropBar->setFloatable (false);
    addToolBar (Qt::TopToolBarArea, cropBar);
    // The bar is shown and hidden by the crop action only, not from the toolbar context menu
    cropBar->toggleViewAction ()->setVisible (false);

    cropModeBox = new QComboBox (cropBar);
    cropModeBox->addItem (tr ("Free form"), QSize ());
    cropModeBox->addItem (tr ("1:1 (Square)"), squareRatio);
    // The 17 fixed resolutions of wallpaper-maker
    const QList<QPair<QSize, QString>> presets = {
        { QSize (1280, 720), tr ("HD") }, { QSize (1366, 768), tr ("WXGA") }, { QSize (1920, 1080), tr ("Full HD") },
        { QSize (2560, 1440), tr ("QHD") }, { QSize (3840, 2160), tr ("4K UHD") }, { QSize (4096, 2160), tr ("Cinema 4K") },
        { QSize (7680, 4320), tr ("8K UHD") }, { QSize (1920, 1200), tr ("WUXGA") }, { QSize (2560, 1600), tr ("WQXGA") },
        { QSize (3840, 2400), tr ("WQUXGA") }, { QSize (2256, 1504), tr ("3:2 Tablet") }, { QSize (2880, 1920), tr ("3:2 High-res") },
        { QSize (3000, 2000), tr ("3:2 Ultra") }, { QSize (2560, 1080), tr ("Ultrawide") }, { QSize (3440, 1440), tr ("Ultrawide QHD") },
        { QSize (5120, 2160), tr ("5K Ultrawide") }, { QSize (5120, 1440), tr ("Super Ultrawide") }
    };
    for (const QPair<QSize, QString> &preset : presets)
    {
        cropModeBox->addItem (tr ("%1 x %2 (%3)").arg (preset.first.width ()).arg (preset.first.height ()).arg (preset.second), preset.first);
    }
    cropPortraitBox = new QCheckBox (tr ("Portrait"), cropBar);
    cropSizeLabel = new QLabel (cropBar);
    QPushButton *applyButton = new QPushButton (tr ("Apply"), cropBar);
    QPushButton *cancelButton = new QPushButton (tr ("Cancel"), cropBar);

    cropBar->addWidget (new QLabel (tr ("Crop:"), cropBar));
    cropBar->addWidget (cropModeBox);
    cropBar->addWidget (cropPortraitBox);
    cropBar->addWidget (applyButton);
    cropBar->addWidget (cancelButton);
    cropBar->addWidget (cropSizeLabel);
    cropBar->hide ();

    connect (cropModeBox, &QComboBox::currentIndexChanged, this, &MainUI::cropModeChanged);
    connect (cropPortraitBox, &QCheckBox::toggled, this, &MainUI::cropModeChanged);
    connect (applyButton, &QPushButton::clicked, this, &MainUI::applyCrop);
    connect (cancelButton, &QPushButton::clicked, this, [this] () { ui->action_Crop->setChecked (false); });
    connect (ui->photoView, &PhotoView::cropChanged, this, &MainUI::updateCropSize);
}

QSize MainUI::cropPresetSize () const
{
    const QSize size = cropModeBox->currentData ().toSize ();
    if (!size.isEmpty () && cropPortraitBox->isChecked ()) { return size.transposed (); }
    return size;
}

void MainUI::cropToggled (bool enabled)
{
    if (enabled && actualImage.isNull ())
    {
        ui->action_Crop->setChecked (false);
        return;
    }
    cropBar->setVisible (enabled);
    if (enabled)
    {
        // The image must not change under a crop that is being set up
        ui->action_Slideshow->setChecked (false);
        ui->action_Latest_Image->setChecked (false);
        // Showing the bar makes the view smaller. The crop frame is set up after that
        // layout change, or the image would not fill the frame of a preset.
        QTimer::singleShot (0, this, &MainUI::cropModeChanged);
    }
    else
    {
        ui->photoView->stopCrop ();
    }
}

void MainUI::cropModeChanged ()
{
    cropPortraitBox->setEnabled (!cropModeBox->currentData ().toSize ().isEmpty ());
    if (!ui->action_Crop->isChecked ()) { return; }
    ui->photoView->startCrop (cropPresetSize ());
    updateCropSize ();
}

void MainUI::updateCropSize ()
{
    const QSize presetSize = cropPresetSize ();
    if (!presetSize.isEmpty ())
    {
        cropSizeLabel->setText (tr ("Move and zoom the image under the frame"));
        return;
    }
    const QRect area = ui->photoView->cropRect ();
    cropSizeLabel->setText (area.isEmpty () ? tr ("Drag a rectangle on the image") : tr ("%1 x %2").arg (area.width ()).arg (area.height ()));
}

void MainUI::applyCrop ()
{
    const QString source = photoList->currentPath ();
    const QImage image = displayedImage ();
    const QSize presetSize = cropPresetSize ();
    const QRect selected = ui->photoView->cropRect ();
    const QRect area = selected.intersected (image.rect ());
    if (source.isEmpty () || area.isEmpty ())
    {
        statusBar ()->showMessage (tr ("Select an area of the image first."), 5000);
        return;
    }
    // A preset must be filled completely by the image. Two screen pixels are allowed for rounding.
    const int tolerance = qCeil (2.0 / ui->photoView->zoomFactor ());
    if (!presetSize.isEmpty () && (selected.width () - area.width () > tolerance || selected.height () - area.height () > tolerance))
    {
        statusBar ()->showMessage (tr ("The frame reaches beyond the image. Zoom in or move the image until the frame is filled."), 8000);
        return;
    }

    QImage result = image.copy (area);
    if (presetSize == squareRatio)
    {
        // The pixels of the image are kept. Rounding can make one side longer, so the shorter side is used.
        const int side = qMin (area.width (), area.height ());
        result = image.copy (QRect (area.topLeft (), QSize (side, side)));
    }
    else if (!presetSize.isEmpty ())
    {
        result = result.scaled (presetSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    const QString note = tr ("Size of the cropped image: %1 x %2").arg (result.width ()).arg (result.height ());
    const QString target = askSaveTarget (tr ("Save Cropped Image"), tr ("How should the cropped image be saved?"), note, source, "_cropped");
    if (target.isEmpty ()) { return; }

    QString error;
    if (!writeEditedImage (result, source, target, &error))
    {
        QMessageBox::warning (this, tr ("Crop"), tr ("Cannot write %1: %2").arg (QDir::toNativeSeparators (target), error));
        return;
    }
    ui->action_Crop->setChecked (false);
    fileWritten (target);
}
