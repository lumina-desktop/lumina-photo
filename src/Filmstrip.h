//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#ifndef _LUMINA_PHOTO_FILMSTRIP_H
#define _LUMINA_PHOTO_FILMSTRIP_H

#include <QDockWidget>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QListWidget>
#include <QMenu>
#include <QStringList>

// A single row of thumbnails for the images in the file list.
// Thumbnails are decoded on a worker thread, one at a time, visible items first.
class Filmstrip : public QDockWidget
{
    Q_OBJECT
    public:
    explicit Filmstrip (QWidget *parent = nullptr);
    ~Filmstrip ();

    void setPaths (const QStringList &paths);
    void setCurrentPath (const QString &path);
    void setContextMenu (QMenu *menu); // shown on right click, not owned
    void refreshThumbnail (const QString &path); // the file was written again, decode it again

    static QImage readThumbnail (const QString &path, int size);

    signals:
    void pathActivated (const QString &path);
    // Files from another application were dropped on the strip
    void filesDropped (const QStringList &paths);

    protected:
    void showEvent (QShowEvent *event) override;

    private slots:
    void loadNextThumbnail ();
    void thumbnailReady (const QString &path, const QImage &image);

    private:
    friend class FilmstripList; // the list widget of the strip, defined in Filmstrip.cpp
    QListWidgetItem *itemForPath (const QString &path) const;
    QString shownPath; // the path given to setCurrentPath

    const int thumbnailSize = 96;
    QListWidget *list;
    QMenu *contextMenu = nullptr;
    QIcon placeholderIcon;
    QHash<QString, QIcon> thumbnails; // finished thumbnails by file path
    bool isLoading = false;
};

#endif
