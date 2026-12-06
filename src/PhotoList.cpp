//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#include "PhotoList.h"

#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QImageReader>
#include <algorithm>

PhotoList::PhotoList (QObject *parent) : QObject (parent)
{
    // Every format the installed Qt plugins can read, except documents
    const QList<QByteArray> formats = QImageReader::supportedImageFormats ();
    for (const QByteArray &format : formats)
    {
        if (format == "pdf") { continue; }
        nameFilters << "*." + QString::fromLatin1 (format);
    }
    pollTimer.setInterval (1000);
    connect (&pollTimer, &QTimer::timeout, this, &PhotoList::checkDirectory);
}

void PhotoList::setPolling (bool enabled)
{
    if (enabled) { pollTimer.start (); }
    else { pollTimer.stop (); }
}

void PhotoList::checkDirectory ()
{
    if (directoryPath.isEmpty ()) { return; }
    // One stat call. The directory time changes when files are added, removed, or renamed.
    const QDateTime modified = QFileInfo (directoryPath).lastModified ();
    // File systems with a one second time stamp can hide a change made in the same second
    // as the last scan, so a directory changed within the last two seconds is read again.
    const bool changedJustNow = modified.secsTo (QDateTime::currentDateTime ()) < 2;
    if (modified != scannedModified || changedJustNow)
    {
        rescan ();
    }
}

QString PhotoList::newestPath () const
{
    QString newest;
    QDateTime newestTime;
    for (const QFileInfo &entry : entries)
    {
        if (newest.isEmpty () || entry.lastModified () > newestTime)
        {
            newest = entry.absoluteFilePath ();
            newestTime = entry.lastModified ();
        }
    }
    return newest;
}

void PhotoList::setFiles (const QStringList &paths)
{
    entries.clear ();
    directoryPath.clear ();
    for (const QString &path : paths)
    {
        entries << QFileInfo (path);
    }
    index = entries.isEmpty () ? -1 : 0;
    emit listChanged ();
    emit currentChanged (currentPath ());
}

void PhotoList::scanDirectory (const QString &newDirectoryPath)
{
    directoryPath = newDirectoryPath;
    // Attaching a directory is a change even when the files are the same
    if (!rescan ()) { emit listChanged (); }
}

bool PhotoList::rescan ()
{
    if (directoryPath.isEmpty ()) { return false; }
    const QString oldPath = currentPath ();
    const int oldIndex = index;
    const QStringList oldPaths = paths ();

    // File names and stat data only. No image is decoded here.
    scannedModified = QFileInfo (directoryPath).lastModified ();
    entries = QDir (directoryPath).entryInfoList (nameFilters, QDir::Files);
    // Keep a current file that the name filter did not match (for example no file extension)
    if (!oldPath.isEmpty () && QFileInfo::exists (oldPath) && indexOfPath (oldPath) < 0)
    {
        entries << QFileInfo (oldPath);
    }
    sortEntries ();

    index = indexOfPath (oldPath);
    if (index >= 0 && paths () == oldPaths) { return false; } // same files, same current file
    const bool currentLost = (index < 0);
    if (currentLost)
    {
        // No current file before, or it was removed: take the nearest position
        index = entries.isEmpty () ? -1 : qBound (0, oldIndex, entries.count () - 1);
    }
    emit listChanged ();
    if (currentLost && !(oldPath.isEmpty () && index < 0))
    {
        emit currentChanged (currentPath ());
    }
    return true;
}

bool PhotoList::hasDirectory () const
{
    return !directoryPath.isEmpty ();
}

QString PhotoList::directory () const
{
    return directoryPath;
}

int PhotoList::count () const
{
    return entries.count ();
}

int PhotoList::currentIndex () const
{
    return index;
}

QString PhotoList::currentPath () const
{
    if (index < 0 || index >= entries.count ()) { return QString (); }
    return entries.at (index).absoluteFilePath ();
}

QStringList PhotoList::paths () const
{
    QStringList result;
    for (const QFileInfo &entry : entries)
    {
        result << entry.absoluteFilePath ();
    }
    return result;
}

void PhotoList::setCurrentIndex (int newIndex)
{
    if (newIndex < 0 || newIndex >= entries.count () || newIndex == index) { return; }
    index = newIndex;
    emit currentChanged (currentPath ());
}

void PhotoList::setCurrentPath (const QString &path)
{
    setCurrentIndex (indexOfPath (path));
}

void PhotoList::renameCurrent (const QString &newPath)
{
    if (index < 0 || index >= entries.count ()) { return; }
    entries[index] = QFileInfo (newPath);
    // An explicit list keeps its order. A directory list is sorted, and the new name can have a new position.
    if (!directoryPath.isEmpty ()) { sortEntries (); }
    index = indexOfPath (QFileInfo (newPath).absoluteFilePath ());
    emit listChanged ();
    emit currentChanged (currentPath ());
}

void PhotoList::next ()
{
    // After the last image the list continues with the first image
    if (entries.isEmpty ()) { return; }
    setCurrentIndex ((index + 1) % entries.count ());
}

void PhotoList::previous ()
{
    // Before the first image the list continues with the last image
    if (entries.isEmpty ()) { return; }
    setCurrentIndex (index <= 0 ? entries.count () - 1 : index - 1);
}

void PhotoList::first ()
{
    setCurrentIndex (0);
}

void PhotoList::last ()
{
    setCurrentIndex (entries.count () - 1);
}

void PhotoList::setSort (SortKey newKey, Qt::SortOrder newOrder)
{
    key = newKey;
    order = newOrder;
    const QString oldPath = currentPath ();
    sortEntries ();
    index = indexOfPath (oldPath);
    emit listChanged ();
}

PhotoList::SortKey PhotoList::sortKey () const
{
    return key;
}

Qt::SortOrder PhotoList::sortOrder () const
{
    return order;
}

void PhotoList::sortEntries ()
{
    // Natural order for names: img2 sorts before img10
    QCollator collator;
    collator.setNumericMode (true);
    collator.setCaseSensitivity (Qt::CaseInsensitive);
    const SortKey sortBy = key;

    std::stable_sort (entries.begin (), entries.end (),
                      [&collator, sortBy] (const QFileInfo &left, const QFileInfo &right) {
        if (sortBy == SortDate && left.lastModified () != right.lastModified ())
        {
            return left.lastModified () < right.lastModified ();
        }
        if (sortBy == SortCreated)
        {
            // Some file systems do not record a creation time. The modification time is used for those files.
            const QDateTime leftCreated = left.birthTime ().isValid () ? left.birthTime () : left.lastModified ();
            const QDateTime rightCreated = right.birthTime ().isValid () ? right.birthTime () : right.lastModified ();
            if (leftCreated != rightCreated) { return leftCreated < rightCreated; }
        }
        if (sortBy == SortSize && left.size () != right.size ())
        {
            return left.size () < right.size ();
        }
        if (sortBy == SortType)
        {
            const int typeOrder = collator.compare (left.suffix (), right.suffix ());
            if (typeOrder != 0) { return typeOrder < 0; }
        }
        return collator.compare (left.fileName (), right.fileName ()) < 0;
    });

    if (order == Qt::DescendingOrder)
    {
        std::reverse (entries.begin (), entries.end ());
    }
}

int PhotoList::indexOfPath (const QString &path) const
{
    if (path.isEmpty ()) { return -1; }
    for (int i = 0; i < entries.count (); i++)
    {
        if (entries.at (i).absoluteFilePath () == path) { return i; }
    }
    return -1;
}
