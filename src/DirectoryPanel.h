//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#ifndef _LUMINA_PHOTO_DIRECTORY_PANEL_H
#define _LUMINA_PHOTO_DIRECTORY_PANEL_H

#include <QDockWidget>
#include <QIcon>
#include <QList>
#include <QSet>
#include <QStandardItemModel>
#include <QString>
#include <QStringList>
#include <QTreeView>
#include <QVariantAnimation>

// Side panel with the directory tree of the file system. A click on a directory emits
// directoryActivated. The panel only shows the tree. MainUI opens the directory.
//
// The directories are read in worker threads, thus a slow disk does not stop the window.
// A directory on a network file system is not read until the user opens it in the tree.
class DirectoryPanel : public QDockWidget
{
    Q_OBJECT
    public:
    explicit DirectoryPanel (QWidget *parent = nullptr);

    // Selects the directory in the tree, opens its branch, and moves it into view.
    // The tree is read in the background, also while the panel is hidden.
    void setDirectory (const QString &directoryPath);

    // Shows the panel with a move in from the left edge, or hides it with a move out.
    // animated false changes the panel immediately.
    void slide (bool visible, bool animated);

    signals:
    void directoryActivated (const QString &directoryPath);

    private slots:
    void itemClicked (const QModelIndex &index);
    void itemExpanded (const QModelIndex &index);
    void reveal (); // brings the tree to currentDirectory, as far as the directories are read

    private:
    // One mounted file system
    struct Mount
    {
        QString rootPath;
        bool isNetwork;
    };

    QStandardItem *makeItem (const QString &name, const QString &path);
    void readMounts ();                             // reads the list of file systems in a worker thread
    void mountsRead (const QList<Mount> &newMounts); // result of readMounts
    Mount mountOf (const QString &path) const;      // the file system that contains the path
    bool isDeferred (const QString &path) const;    // true: do not read this directory without the user
    void readDirectory (QStandardItem *item);       // reads the subdirectories in a worker thread
    void directoryRead (const QString &path, const QStringList &names); // result of readDirectory
    void moveToSelected ();                         // moves the selected directory into view

    const int panelWidth = 260;
    QStandardItemModel *model;
    QStandardItem *rootItem;
    QTreeView *tree;
    QIcon folderIcon;
    QIcon loadingIcon;
    QString currentDirectory;
    QList<Mount> mounts;
    bool mountsKnown = false;
    bool mountsReadActive = false;
    QSet<QString> openedMounts; // network file systems that the user opened in the tree
    QSet<QString> readsActive;  // directories that a worker thread reads now
    bool revealPending = false; // the tree is not at currentDirectory yet
    bool revealActive = false;  // reveal () expands items now, this is not an action of the user
    QVariantAnimation slideAnimation;
};

#endif
