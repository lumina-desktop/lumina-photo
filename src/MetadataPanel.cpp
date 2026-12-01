//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#include "MetadataPanel.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHeaderView>
#include <QImageReader>
#include <QLocale>
#include <QRegularExpression>
#include <QVBoxLayout>

MetadataPanel::MetadataPanel (QWidget *parent) : QDockWidget (tr ("Metadata"), parent)
{
    setObjectName ("metadataPanel");
    setFeatures (QDockWidget::NoDockWidgetFeatures);

    QWidget *content = new QWidget (this);
    filterEdit = new QLineEdit (content);
    filterEdit->setPlaceholderText (tr ("Filter"));
    filterEdit->setClearButtonEnabled (true);
    tree = new QTreeWidget (content);
    tree->setColumnCount (3);
    tree->setHeaderLabels (QStringList () << tr ("Group") << tr ("Tag") << tr ("Value"));
    tree->setRootIsDecorated (false);
    tree->setAlternatingRowColors (true);
    tree->setSelectionMode (QAbstractItemView::ExtendedSelection);
    tree->setContextMenuPolicy (Qt::ActionsContextMenu);
    noticeLabel = new QLabel (content);
    noticeLabel->setWordWrap (true);
    noticeLabel->hide ();

    QVBoxLayout *layout = new QVBoxLayout (content);
    layout->setContentsMargins (4, 4, 4, 4);
    layout->addWidget (filterEdit);
    layout->addWidget (tree);
    layout->addWidget (noticeLabel);
    setWidget (content);
    content->setMinimumWidth (320);

    // Copy works in the tree only, so it does not take Ctrl+C away from the rest of the window
    QAction *copyAction = new QAction (tr ("Copy"), tree);
    copyAction->setShortcut (QKeySequence::Copy);
    copyAction->setShortcutContext (Qt::WidgetShortcut);
    tree->addAction (copyAction);

    loadTimer.setSingleShot (true);
    loadTimer.setInterval (250);
    connect (&loadTimer, &QTimer::timeout, this, &MetadataPanel::load);
    connect (filterEdit, &QLineEdit::textChanged, this, &MetadataPanel::applyFilter);
    connect (copyAction, &QAction::triggered, this, &MetadataPanel::copySelection);
}

void MetadataPanel::setFile (const QString &path, const QSize &imageSize, bool readTags)
{
    filePath = path;
    pixelSize = imageSize;
    tagsWanted = readTags;
    isLoaded = false;
    // Nothing is read while the panel is hidden. showEvent starts the load.
    if (isVisible ()) { loadTimer.start (); }
}

void MetadataPanel::showEvent (QShowEvent *event)
{
    QDockWidget::showEvent (event);
    if (!isLoaded) { loadTimer.start (); }
}

void MetadataPanel::stopProcess ()
{
    if (process == nullptr) { return; }
    // The result of an older file must not arrive in the list of the current one
    process->disconnect (this);
    process->kill ();
    process->deleteLater ();
    process = nullptr;
}

void MetadataPanel::load ()
{
    stopProcess ();
    tree->clear ();
    noticeLabel->hide ();
    isLoaded = true;
    if (filePath.isEmpty ()) { return; }

    // Facts that need no metadata reader
    const QFileInfo info (filePath);
    const QString group = tr ("File");
    addRow (group, tr ("Name"), info.fileName ());
    addRow (group, tr ("Folder"), QDir::toNativeSeparators (info.absolutePath ()));
    addRow (group, tr ("Size"), QLocale ().formattedDataSize (info.size ()));
    addRow (group, tr ("Modified"), QLocale ().toString (info.lastModified (), QLocale::ShortFormat));
    if (pixelSize.isValid ())
    {
        addRow (group, tr ("Dimensions"), tr ("%1 x %2").arg (pixelSize.width ()).arg (pixelSize.height ()));
    }
    addRow (group, tr ("Format"), QString::fromLatin1 (QImageReader::imageFormat (filePath)));
    applyFilter ();
    if (!tagsWanted) { return; }

    // Same call as qexif: all tags, with group names, with tag names in place of descriptions
    process = new QProcess (this);
    QProcess *startedProcess = process;
    connect (process, &QProcess::finished, this, [this, startedProcess] () {
        if (startedProcess != process) { return; }
        const QList<QStringList> rows = parseExiftoolOutput (QString::fromUtf8 (process->readAllStandardOutput ()));
        for (const QStringList &row : rows)
        {
            addRow (row.at (0), row.at (1), row.at (2));
        }
        tree->resizeColumnToContents (0);
        tree->resizeColumnToContents (1);
        applyFilter ();
        process->deleteLater ();
        process = nullptr;
    });
    connect (process, &QProcess::errorOccurred, this, [this, startedProcess] (QProcess::ProcessError error) {
        if (startedProcess != process || error != QProcess::FailedToStart) { return; }
        noticeLabel->setText (tr ("The exiftool program is not installed. Only the file information is shown."));
        noticeLabel->show ();
        process->deleteLater ();
        process = nullptr;
    });
    process->start ("exiftool", QStringList () << "-a" << "-G1" << "-s" << filePath);
}

QList<QStringList> MetadataPanel::parseExiftoolOutput (const QString &output)
{
    // A line looks like: [IFD0]          Orientation                     : Rotate 90 CW
    static const QRegularExpression linePattern ("^\\[(.+?)\\]\\s+(\\S+)\\s*: ?(.*)$");
    QList<QStringList> rows;
    const QStringList lines = output.split ('\n', Qt::SkipEmptyParts);
    for (const QString &line : lines)
    {
        const QRegularExpressionMatch match = linePattern.match (line.trimmed ());
        if (match.hasMatch ())
        {
            rows << (QStringList () << match.captured (1) << match.captured (2) << match.captured (3));
        }
    }
    return rows;
}

void MetadataPanel::addRow (const QString &group, const QString &tag, const QString &value)
{
    QTreeWidgetItem *item = new QTreeWidgetItem (tree, QStringList () << group << tag << value);
    item->setToolTip (2, value);
}

void MetadataPanel::applyFilter ()
{
    const QString text = filterEdit->text ();
    for (int row = 0; row < tree->topLevelItemCount (); row++)
    {
        QTreeWidgetItem *item = tree->topLevelItem (row);
        const bool matches = text.isEmpty ()
                             || item->text (0).contains (text, Qt::CaseInsensitive)
                             || item->text (1).contains (text, Qt::CaseInsensitive)
                             || item->text (2).contains (text, Qt::CaseInsensitive);
        item->setHidden (!matches);
    }
}

void MetadataPanel::copySelection ()
{
    QStringList lines;
    const QList<QTreeWidgetItem *> selected = tree->selectedItems ();
    for (const QTreeWidgetItem *item : selected)
    {
        lines << item->text (1) + ": " + item->text (2);
    }
    if (!lines.isEmpty ()) { QApplication::clipboard ()->setText (lines.join ("\n")); }
}
