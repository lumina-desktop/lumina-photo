//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#include "DirectoryPanel.h"

#include <LuminaXDG.h>
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileIconProvider>
#include <QHeaderView>
#include <QPointer>
#include <QScrollBar>
#include <QStorageInfo>
#include <QThreadPool>
#include <QTimer>
#include <algorithm>

// Item data: the full path of the directory. The "Loading..." row has no path.
static const int PathRole = Qt::UserRole;
// Item data: true when the subdirectories of the item are in the tree
static const int LoadedRole = Qt::UserRole + 1;

// Returns true for a file system type that gets its data from a different computer.
// An automount point is included, because a read of it can mount a network file system.
static bool isNetworkType (const QString &type)
{
    static const QStringList networkTypes = { "nfs", "nfs4", "cifs", "smb3", "smbfs", "sshfs", "9p", "afs", "ceph",
                                              "glusterfs", "lustre", "coda", "ncpfs", "davfs", "davfs2", "rclone",
                                              "s3fs", "curlftpfs", "gvfsd-fuse", "autofs" };
    // A FUSE file system has a prefix, for example "fuse.sshfs"
    return networkTypes.contains (type.section ('.', -1));
}

// Sort sequence of the names: no difference between capital and small letters.
// Names that are equal without the case are sorted with the case, thus the sequence is always the same.
static bool nameBefore (const QString &first, const QString &second)
{
    const int result = QString::compare (first, second, Qt::CaseInsensitive);
    return result != 0 ? result < 0 : first < second;
}

DirectoryPanel::DirectoryPanel (QWidget *parent) : QDockWidget (tr ("Directories"), parent)
{
    setObjectName ("directoryPanel");
    setFeatures (QDockWidget::NoDockWidgetFeatures);
    // An empty title bar has no minimum width. Thus the panel can have each width during the move.
    setTitleBarWidget (new QWidget (this));

    folderIcon = QFileIconProvider ().icon (QFileIconProvider::Folder);
    loadingIcon = LXDG::findIcon ("view-refresh", "");

    // The tree starts with the root directory only. No directory is read here.
    model = new QStandardItemModel (this);
    rootItem = makeItem ("/", "/");
    model->appendRow (rootItem);

    tree = new QTreeView (this);
    tree->setModel (model);
    tree->setHeaderHidden (true);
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
        // The tree was read while the panel was hidden. The position is correct only with the full width.
        else { moveToSelected (); }
    });

    connect (tree, &QTreeView::clicked, this, &DirectoryPanel::itemClicked);
    connect (tree, &QTreeView::expanded, this, &DirectoryPanel::itemExpanded);
}

QStandardItem *DirectoryPanel::makeItem (const QString &name, const QString &path)
{
    QStandardItem *item = new QStandardItem (folderIcon, name);
    item->setData (path, PathRole);
    item->setData (false, LoadedRole);
    // This row gives the item its arrow. The user sees the row only while the directory is read.
    QStandardItem *loadingRow = new QStandardItem (loadingIcon, tr ("Loading..."));
    loadingRow->setFlags (Qt::NoItemFlags);
    item->appendRow (loadingRow);
    return item;
}

void DirectoryPanel::setDirectory (const QString &directoryPath)
{
    const QString cleanDirectory = directoryPath.isEmpty () ? QString () : QDir::cleanPath (directoryPath);
    if (cleanDirectory == currentDirectory) { return; }
    currentDirectory = cleanDirectory;
    revealPending = true;
    // The timer starts the work after the events that are in the queue now.
    // Thus the image is on the screen before the first directory is read.
    QTimer::singleShot (0, this, &DirectoryPanel::reveal);
}

void DirectoryPanel::readMounts ()
{
    if (mountsReadActive) { return; }
    mountsReadActive = true;
    QPointer<DirectoryPanel> panel (this);
    QThreadPool::globalInstance ()->start ([panel] () {
        QList<Mount> newMounts;
        // The mount table of Linux is a text file. A read of it does not go to the network.
        QFile table ("/proc/self/mounts");
        if (table.open (QIODevice::ReadOnly))
        {
            const QStringList lines = QString::fromLocal8Bit (table.readAll ()).split ('\n', Qt::SkipEmptyParts);
            for (int i = 0; i < lines.count (); i++)
            {
                // Fields: device, mount point, type. A space in a path is written as \040.
                const QStringList fields = lines.at (i).split (' ');
                if (fields.count () < 3) { continue; }
                QString rootPath = fields.at (1);
                rootPath.replace ("\\040", " ");
                newMounts.append ({ rootPath, isNetworkType (fields.at (2)) });
            }
        }
        else
        {
            // Other operating systems
            const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes ();
            for (int i = 0; i < volumes.count (); i++)
            {
                newMounts.append ({ volumes.at (i).rootPath (), isNetworkType (QString::fromLatin1 (volumes.at (i).fileSystemType ())) });
            }
        }
        // The result goes to the thread of the window
        QMetaObject::invokeMethod (qApp, [panel, newMounts] () {
            if (panel) { panel->mountsRead (newMounts); }
        }, Qt::QueuedConnection);
    });
}

void DirectoryPanel::mountsRead (const QList<Mount> &newMounts)
{
    mounts = newMounts;
    mountsKnown = true;
    mountsReadActive = false;
    if (revealPending) { reveal (); }
}

DirectoryPanel::Mount DirectoryPanel::mountOf (const QString &path) const
{
    // The file system with the longest mount point that contains the path
    Mount result = { "/", false };
    for (int i = 0; i < mounts.count (); i++)
    {
        const QString &rootPath = mounts.at (i).rootPath;
        const bool contains = rootPath == "/" || path == rootPath || path.startsWith (rootPath + "/");
        if (contains && rootPath.length () >= result.rootPath.length ()) { result = mounts.at (i); }
    }
    return result;
}

bool DirectoryPanel::isDeferred (const QString &path) const
{
    const Mount mount = mountOf (path);
    return mount.isNetwork && !openedMounts.contains (mount.rootPath);
}

void DirectoryPanel::readDirectory (QStandardItem *item)
{
    const QString path = item->data (PathRole).toString ();
    if (path.isEmpty () || readsActive.contains (path)) { return; }
    readsActive.insert (path);
    QPointer<DirectoryPanel> panel (this);
    QThreadPool::globalInstance ()->start ([panel, path] () {
        // Directories only, hidden directories included
        QStringList names;
        QDirIterator iterator (path, QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
        while (iterator.hasNext ())
        {
            iterator.next ();
            names.append (iterator.fileName ());
        }
        std::sort (names.begin (), names.end (), nameBefore);
        // The result goes to the thread of the window
        QMetaObject::invokeMethod (qApp, [panel, path, names] () {
            if (panel) { panel->directoryRead (path, names); }
        }, Qt::QueuedConnection);
    });
}

void DirectoryPanel::directoryRead (const QString &path, const QStringList &names)
{
    readsActive.remove (path);
    // Find the item of the path. It can be gone, if a parent directory was read again.
    QStandardItem *item = rootItem;
    const QStringList parts = path.split ('/', Qt::SkipEmptyParts);
    for (int i = 0; i < parts.count () && item != nullptr; i++)
    {
        QStandardItem *child = nullptr;
        for (int row = 0; row < item->rowCount () && child == nullptr; row++)
        {
            if (item->child (row)->text () == parts.at (i) && !item->child (row)->data (PathRole).toString ().isEmpty ())
            {
                child = item->child (row);
            }
        }
        item = child;
    }
    if (item == nullptr) { return; }

    // Remove the "Loading..." row and the directories that do not exist now
    const QSet<QString> nameSet (names.begin (), names.end ());
    for (int row = item->rowCount () - 1; row >= 0; row--)
    {
        const QStandardItem *child = item->child (row);
        if (child->data (PathRole).toString ().isEmpty () || !nameSet.contains (child->text ())) { item->removeRow (row); }
    }
    // Add the directories that are not in the tree. The rows and the names have the same sort
    // sequence, thus a name that is not at its row position is a new name.
    const QString prefix = path == "/" ? path : path + "/";
    if (item->rowCount () == 0)
    {
        QList<QStandardItem *> children;
        for (int i = 0; i < names.count (); i++)
        {
            children.append (makeItem (names.at (i), prefix + names.at (i)));
        }
        item->appendRows (children);
    }
    else
    {
        for (int i = 0; i < names.count (); i++)
        {
            if (i < item->rowCount () && item->child (i)->text () == names.at (i)) { continue; }
            item->insertRow (i, makeItem (names.at (i), prefix + names.at (i)));
        }
    }
    item->setData (true, LoadedRole);
    if (revealPending) { reveal (); }
}

void DirectoryPanel::reveal ()
{
    if (currentDirectory.isEmpty ()) { return; }
    if (!mountsKnown)
    {
        // mountsRead calls this function again
        readMounts ();
        return;
    }
    // Go down the tree from the root directory to currentDirectory
    QStandardItem *item = rootItem;
    const QStringList parts = currentDirectory.split ('/', Qt::SkipEmptyParts);
    bool stoppedAtNetwork = false;
    int depth = 0;
    for (; depth < parts.count (); depth++)
    {
        if (!item->data (LoadedRole).toBool ())
        {
            if (isDeferred (item->data (PathRole).toString ()))
            {
                // A network file system is not read until the user opens it
                stoppedAtNetwork = true;
                break;
            }
            // directoryRead calls this function again
            readDirectory (item);
            return;
        }
        QStandardItem *child = nullptr;
        for (int row = 0; row < item->rowCount () && child == nullptr; row++)
        {
            if (item->child (row)->text () == parts.at (depth)) { child = item->child (row); }
        }
        // The directory does not exist now. The tree stays at its parent directory.
        if (child == nullptr) { break; }
        item = child;
    }
    // The move continues when the user opens the network file system
    revealPending = stoppedAtNetwork;

    // Open all parent directories. They are read already. The selection is in the same
    // block, because the tree also opens the parent directories when the selection changes.
    revealActive = true;
    tree->setCurrentIndex (item->index ());
    for (QStandardItem *parent = item->parent (); parent != nullptr; parent = parent->parent ())
    {
        tree->expand (parent->index ());
    }
    revealActive = false;
    // Open the directory itself to show its subdirectories. itemExpanded reads them.
    const bool isAtTarget = depth == parts.count ();
    if (isAtTarget && !isDeferred (item->data (PathRole).toString ())) { tree->expand (item->index ()); }
    moveToSelected ();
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

void DirectoryPanel::itemExpanded (const QModelIndex &index)
{
    if (revealActive) { return; }
    QStandardItem *item = model->itemFromIndex (index);
    const QString path = item->data (PathRole).toString ();
    if (path.isEmpty ()) { return; }
    // The user opened this directory. If it is on a network file system, that file system
    // is read without a new action of the user from now on.
    openedMounts.insert (mountOf (path).rootPath);
    // A directory that is in the tree already is read again, to show new subdirectories
    readDirectory (item);
}

void DirectoryPanel::itemClicked (const QModelIndex &index)
{
    const QString directoryPath = index.data (PathRole).toString ();
    if (directoryPath.isEmpty ()) { return; }
    // The tree already shows this directory, thus it must not move when MainUI calls setDirectory
    revealPending = false;
    currentDirectory = directoryPath;
    tree->expand (index);
    emit directoryActivated (directoryPath);
}

void DirectoryPanel::slide (bool visible, bool animated)
{
    slideAnimation.stop ();
    // The file systems can change while the program runs
    if (visible) { readMounts (); }
    if (!animated)
    {
        tree->setFixedWidth (visible ? panelWidth : 0);
        setVisible (visible);
        // The tree has its new width after the events that are in the queue now
        if (visible) { QTimer::singleShot (0, this, &DirectoryPanel::moveToSelected); }
        return;
    }
    // A move that was stopped continues from the width that the panel has now
    const int startWidth = isHidden () ? 0 : tree->width ();
    if (visible) { show (); }
    slideAnimation.setStartValue (startWidth);
    slideAnimation.setEndValue (visible ? panelWidth : 0);
    slideAnimation.start ();
}
