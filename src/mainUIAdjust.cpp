//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
// The parts of MainUI that belong to the edit panel: preview, save, adjustments files, rename.
#include "mainUI.h"
#include "ui_mainUI.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QSaveFile>
#include <QStatusBar>

// Settings key "last-adjustments": the text of the adjustments that were saved most recently

void MainUI::editPanelToggled (bool enabled)
{
    // In full screen the panel stays hidden. It returns when full screen is left.
    editPanel->slide (enabled && !isFullScreen (), true);
    updatePreview ();
}

bool MainUI::adjustmentsActive () const
{
    return ui->action_Edit_Panel->isChecked () && movie == nullptr && !actualImage.isNull ()
           && !editPanel->adjustments ().isNeutral ();
}

void MainUI::updatePreview ()
{
    // An animation shows its own frames
    if (actualImage.isNull () || movie != nullptr) { return; }
    // The size of the image does not change, thus the zoom and the position of the view stay
    const QImage image = adjustmentsActive () ? applyAdjustments (actualImage, editPanel->adjustments ()) : actualImage;
    pixmapItem->setPixmap (QPixmap::fromImage (image));
}

void MainUI::saveEditedImage ()
{
    const QString source = photoList->currentPath ();
    if (source.isEmpty () || actualImage.isNull ()) { return; }
    if (!adjustmentsActive ())
    {
        statusBar ()->showMessage (tr ("The image has no adjustments. Move a slider first."), 5000);
        return;
    }

    const QString target = askSaveTarget (tr ("Save Edited Image"), tr ("How should the edited image be saved?"), QString (), source, "_edited");
    if (target.isEmpty ()) { return; }

    QString error;
    if (!writeEditedImage (displayedImage (), source, target, &error))
    {
        QMessageBox::warning (this, tr ("Save Edited Image"), tr ("Cannot write %1: %2").arg (QDir::toNativeSeparators (target), error));
        return;
    }
    // When the original was replaced, fileWritten loads it again and the panel goes back to the
    // neutral values. Thus the adjustments are not applied a second time.
    fileWritten (target);
}

QString MainUI::adjustmentsPath (const QString &imagePath) const
{
    return imagePath + ".txt";
}

void MainUI::saveAdjustments ()
{
    const QString source = photoList->currentPath ();
    if (source.isEmpty ()) { return; }
    const QString target = adjustmentsPath (source);

    // An adjustments file is replaced without a question. A different text file with the same name is not.
    QFile oldFile (target);
    if (oldFile.open (QIODevice::ReadOnly))
    {
        const bool isOurFile = Adjustments::isAdjustmentsText (QString::fromUtf8 (oldFile.read (100)));
        oldFile.close ();
        if (!isOurFile && !confirmOverwrite (target)) { return; }
    }

    const QString text = editPanel->adjustments ().toText ();
    const QByteArray data = text.toUtf8 ();
    QSaveFile file (target);
    if (!file.open (QIODevice::WriteOnly) || file.write (data) != data.size () || !file.commit ())
    {
        QMessageBox::warning (this, tr ("Save Adjustments"), tr ("Cannot write %1: %2").arg (QDir::toNativeSeparators (target), file.errorString ()));
        return;
    }
    settings->setValue ("last-adjustments", text);
    statusBar ()->showMessage (tr ("Saved %1").arg (QDir::toNativeSeparators (target)), 5000);
}

void MainUI::applyAdjustmentsText (const QString &text, const QString &sourceName)
{
    Adjustments values;
    if (!Adjustments::fromText (text, &values))
    {
        statusBar ()->showMessage (tr ("%1 has no adjustments.").arg (sourceName), 5000);
        return;
    }
    editPanel->setAdjustments (values);
    statusBar ()->showMessage (tr ("Loaded the adjustments of %1").arg (sourceName), 5000);
}

void MainUI::loadLastAdjustments ()
{
    const QString text = settings->value ("last-adjustments").toString ();
    if (text.isEmpty ())
    {
        statusBar ()->showMessage (tr ("No adjustments were saved until now."), 5000);
        return;
    }
    applyAdjustmentsText (text, tr ("the last save"));
}

void MainUI::loadAdjustmentsFile ()
{
    const QString source = photoList->currentPath ();
    const QString startDirectory = source.isEmpty () ? ppath : QFileInfo (source).absolutePath ();
    const QString path = QFileDialog::getOpenFileName (this, tr ("Load Adjustments"), startDirectory,
                                                       tr ("Adjustments files (*.txt);;All files (*)"));
    if (path.isEmpty ()) { return; }

    QFile file (path);
    if (!file.open (QIODevice::ReadOnly))
    {
        statusBar ()->showMessage (tr ("Cannot read %1: %2").arg (QDir::toNativeSeparators (path), file.errorString ()), 5000);
        return;
    }
    // An adjustments file is small. The limit prevents the load of a large file that was selected by mistake.
    applyAdjustmentsText (QString::fromUtf8 (file.read (65536)), QFileInfo (path).fileName ());
}

void MainUI::renameCurrent (const QString &newFileName)
{
    const QString source = photoList->currentPath ();
    if (source.isEmpty ()) { return; }
    const QFileInfo sourceInfo (source);
    if (newFileName.contains ('/'))
    {
        statusBar ()->showMessage (tr ("The new name must not contain a directory."), 5000);
        return;
    }
    // The suffix tells other programs the format of the file, thus a rename must keep it
    if (QFileInfo (newFileName).suffix ().compare (sourceInfo.suffix (), Qt::CaseInsensitive) != 0)
    {
        statusBar ()->showMessage (tr ("The new name must end with .%1. Use Convert to change the format.").arg (sourceInfo.suffix ()), 8000);
        return;
    }
    const QString target = sourceInfo.absolutePath () + "/" + newFileName;
    if (QFileInfo::exists (target))
    {
        statusBar ()->showMessage (tr ("%1 already exists. The file was not renamed.").arg (newFileName), 5000);
        return;
    }
    if (!QFile::rename (source, target))
    {
        statusBar ()->showMessage (tr ("Cannot rename %1").arg (QDir::toNativeSeparators (source)), 5000);
        return;
    }
    // The adjustments file has the name of the image, thus it gets the new name too
    if (QFileInfo::exists (adjustmentsPath (source)) && !QFileInfo::exists (adjustmentsPath (target)))
    {
        QFile::rename (adjustmentsPath (source), adjustmentsPath (target));
    }

    // The list shows the file again under its new name, which sets the panel to the neutral values.
    // The image is the same, thus the values of the panel are set again.
    const Adjustments values = editPanel->adjustments ();
    photoList->renameCurrent (target);
    if (!values.isNeutral ()) { editPanel->setAdjustments (values); }
    statusBar ()->showMessage (tr ("Renamed to %1").arg (newFileName), 5000);
}
