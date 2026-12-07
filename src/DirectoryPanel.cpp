//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#include "DirectoryPanel.h"

#include <QDir>
#include <QHeaderView>
#include <QScrollBar>

DirectoryPanel::DirectoryPanel (QWidget *parent) : QDockWidget (tr ("Directories"), parent)
{
    setObjectName ("directoryPanel");
    setFeatures (QDockWidget::NoDockWidgetFeatures);
    // An empty title bar has no minimum width. Thus the panel can have each width during the move.
    setTitleBarWidget (new QWidget (this));

    // Directories only, hidden directories included. The model reads a directory when the
    // tree shows it, thus the full file system is not read.
    model = new QFileSystemModel (this);
    model->setFilter (QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
    // The default folder icon is used. A custom icon needs a file read for each directory.
    model->setOption (QFileSystemModel::DontUseCustomDirectoryIcons);
    model->setRootPath ("/");

    tree = new QTreeView (this);
    tree->setModel (model);
    tree->setHeaderHidden (true);
    // Only the name column is shown
    for (int column = 1; column < model->columnCount (); column++)
    {
        tree->hideColumn (column);
    }
    // The column is as wide as the longest name. A horizontal scroll bar shows the remainder.
    tree->header ()->setStretchLastSection (false);
    tree->header ()->setSectionResizeMode (0, QHeaderView::ResizeToContents);
    tree->setEditTriggers (QAbstractItemView::NoEditTriggers);
    // The tree must not take the keyboard focus, because the arrow keys change the image
    tree->setFocusPolicy (Qt::NoFocus);
    tree->setFixedWidth (0);
    setWidget (tree);

    slideAnimation.setDuration (200);
    slideAnimation.setEasingCurve (QEasingCurve::OutCubic);
    connect (&slideAnimation, &QVariantAnimation::valueChanged, this, [this] (const QVariant &value) {
        tree->setFixedWidth (value.toInt ());
    });
    connect (&slideAnimation, &QVariantAnimation::finished, this, [this] () {
        if (tree->width () == 0) { hide (); }
    });

    connect (tree, &QTreeView::clicked, this, &DirectoryPanel::itemClicked);
    connect (model, &QFileSystemModel::directoryLoaded, this, &DirectoryPanel::directoryLoaded);
}

void DirectoryPanel::setDirectory (const QString &directoryPath)
{
    currentDirectory = directoryPath.isEmpty () ? QString () : QDir::cleanPath (directoryPath);
    if (!isHidden ()) { showDirectory (); }
}

void DirectoryPanel::showDirectory ()
{
    if (currentDirectory.isEmpty () || currentDirectory == shownDirectory) { return; }
    const QModelIndex index = model->index (currentDirectory);
    if (!index.isValid ()) { return; }
    shownDirectory = currentDirectory;
    tree->setCurrentIndex (index);
    // Open the directory and all its parent directories
    for (QModelIndex branch = index; branch.isValid (); branch = branch.parent ())
    {
        tree->expand (branch);
    }
    moveToSelected ();
    // The model reads the directories in a different thread. The position of the directory
    // in the tree is not final until the read is completed (directoryLoaded).
    scrollPending = true;
}

void DirectoryPanel::moveToSelected ()
{
    const QModelIndex index = tree->currentIndex ();
    if (!index.isValid ()) { return; }
    tree->scrollTo (index, QAbstractItemView::PositionAtCenter);
    // Horizontal position: the selected directory is near the left edge, with one level of
    // the tree on its left side. Thus its name and the names of its subdirectories are in view.
    QScrollBar *bar = tree->horizontalScrollBar ();
    bar->setValue (bar->value () + tree->visualRect (index).left () - 2 * tree->indentation ());
}

void DirectoryPanel::directoryLoaded (const QString &loadedPath)
{
    if (!scrollPending) { return; }
    moveToSelected ();
    // The selected directory is loaded last, after its parent directories
    if (QDir::cleanPath (loadedPath) == shownDirectory) { scrollPending = false; }
}

void DirectoryPanel::itemClicked (const QModelIndex &index)
{
    const QString directoryPath = model->filePath (index);
    if (directoryPath.isEmpty ()) { return; }
    // The tree already shows this directory, thus it must not move when MainUI calls setDirectory
    scrollPending = false;
    currentDirectory = directoryPath;
    shownDirectory = directoryPath;
    tree->expand (index);
    emit directoryActivated (directoryPath);
}

void DirectoryPanel::slide (bool visible, bool animated)
{
    slideAnimation.stop ();
    if (visible) { showDirectory (); }
    if (!animated)
    {
        tree->setFixedWidth (visible ? panelWidth : 0);
        setVisible (visible);
        return;
    }
    // A move that was stopped continues from the width that the panel has now
    const int startWidth = isHidden () ? 0 : tree->width ();
    if (visible) { show (); }
    slideAnimation.setStartValue (startWidth);
    slideAnimation.setEndValue (visible ? panelWidth : 0);
    slideAnimation.start ();
}
