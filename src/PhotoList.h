//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#ifndef _LUMINA_PHOTO_PHOTO_LIST_H
#define _LUMINA_PHOTO_PHOTO_LIST_H

#include <QDateTime>
#include <QFileInfoList>
#include <QTimer>
#include <QObject>
#include <QString>
#include <QStringList>

// The list of images the user can step through, and the current position in it.
// The list is either an explicit set of files, or the image files of one directory.
class PhotoList : public QObject
{
    Q_OBJECT
    public:
    // SortDate is the modification time. SortCreated is the creation time.
    enum SortKey { SortName, SortDate, SortCreated, SortSize, SortType };

    explicit PhotoList (QObject *parent = nullptr);

    // Explicit list. No directory is attached and the order is kept as given.
    void setFiles (const QStringList &paths);
    // Attach a directory and fill the list from it. The current file stays current.
    // Without a current file the first file of the directory becomes current.
    void scanDirectory (const QString &directoryPath);
    // Read the attached directory again. Returns false and signals nothing when the list did not change.
    bool rescan ();
    // While polling is on, the attached directory is checked once a second and read again when it changed.
    // A poll is used, not a file system watcher, because a watcher does not see changes
    // made by other machines on a network file system.
    void setPolling (bool enabled);
    // The most recently modified file of the list, as of the last scan
    QString newestPath () const;

    bool hasDirectory () const;
    QString directory () const;

    int count () const;
    int currentIndex () const;
    QString currentPath () const;
    QStringList paths () const;

    void setCurrentIndex (int index);
    void setCurrentPath (const QString &path);
    // Call this after the current file was renamed on disk. The entry gets the new path and stays current.
    void renameCurrent (const QString &newPath);
    // next () and previous () wrap around at the ends of the list
    void next ();
    void previous ();
    void first ();
    void last ();

    void setSort (SortKey key, Qt::SortOrder order);
    SortKey sortKey () const;
    Qt::SortOrder sortOrder () const;

    signals:
    void listChanged ();
    void currentChanged (const QString &path);

    private slots:
    void checkDirectory ();

    private:
    QTimer pollTimer;
    QDateTime scannedModified; // modification time of the directory at the last scan

    void sortEntries ();
    int indexOfPath (const QString &path) const;

    QFileInfoList entries;
    int index = -1;
    QString directoryPath;
    QStringList nameFilters;
    SortKey key = SortName;
    Qt::SortOrder order = Qt::AscendingOrder;
};

#endif
