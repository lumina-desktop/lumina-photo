//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#ifndef _LUMINA_PHOTO_DIRECTORY_PANEL_H
#define _LUMINA_PHOTO_DIRECTORY_PANEL_H

#include <QDockWidget>
#include <QFileSystemModel>
#include <QString>
#include <QTreeView>
#include <QVariantAnimation>

// Side panel with the directory tree of the file system. A click on a directory emits
// directoryActivated. The panel only shows the tree. MainUI opens the directory.
class DirectoryPanel : public QDockWidget
{
    Q_OBJECT
    public:
    explicit DirectoryPanel (QWidget *parent = nullptr);

    // Selects the directory in the tree, opens its branch, and moves it into view.
    // While the panel is hidden the path is only kept. It is shown when the panel opens.
    void setDirectory (const QString &directoryPath);

    // Shows the panel with a move in from the left edge, or hides it with a move out.
    // animated false changes the panel immediately.
    void slide (bool visible, bool animated);

    signals:
    void directoryActivated (const QString &directoryPath);

    private slots:
    void itemClicked (const QModelIndex &index);
    void directoryLoaded (const QString &loadedPath);

    private:
    void showDirectory ();   // brings the tree to currentDirectory
    void moveToSelected ();  // moves the selected directory into view

    const int panelWidth = 260;
    QFileSystemModel *model;
    QTreeView *tree;
    QString currentDirectory;
    QString shownDirectory;     // the directory that the tree shows as selected
    bool scrollPending = false; // the tree must move to the selected directory after the model loaded it
    QVariantAnimation slideAnimation;
};

#endif
