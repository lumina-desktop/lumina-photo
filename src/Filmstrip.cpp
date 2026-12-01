//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#include "Filmstrip.h"

#include <LuminaXDG.h>
#include <QApplication>
#include <QDrag>
#include <QDropEvent>
#include <QMimeData>
#include <QUrl>
#include <QFileInfo>
#include <QImageReader>
#include <QPointer>
#include <QScrollBar>
#include <QThreadPool>

// The thumbnail list with drag and drop of files.
// Drag: the file of a thumbnail goes to another application as a copy.
// Drop: files from another application are reported to the filmstrip.
class FilmstripList : public QListWidget
{
    public:
    explicit FilmstripList (Filmstrip *owner) : QListWidget (owner), strip (owner) {}

    protected:
    void startDrag (Qt::DropActions) override
    {
        const QListWidgetItem *item = currentItem ();
        if (item == nullptr) { return; }
        QMimeData *data = new QMimeData ();
        data->setUrls (QList<QUrl> () << QUrl::fromLocalFile (item->data (Qt::UserRole).toString ()));
        QDrag *drag = new QDrag (this);
        drag->setMimeData (data);
        drag->setPixmap (item->icon ().pixmap (iconSize ()));
        // Only a copy is offered. A move would let the other application remove the file.
        drag->exec (Qt::CopyAction);
        // The press selected the dragged thumbnail. Select the thumbnail of the shown image again.
        strip->setCurrentPath (strip->shownPath);
    }

    void dragEnterEvent (QDragEnterEvent *event) override
    {
        if (isFileDrop (event)) { event->acceptProposedAction (); }
        else { event->ignore (); }
    }

    void dragMoveEvent (QDragMoveEvent *event) override
    {
        if (isFileDrop (event)) { event->acceptProposedAction (); }
        else { event->ignore (); }
    }

    void dropEvent (QDropEvent *event) override
    {
        if (!isFileDrop (event)) { event->ignore (); return; }
        QStringList paths;
        for (const QUrl &url : event->mimeData ()->urls ())
        {
            if (url.isLocalFile ()) { paths.append (url.toLocalFile ()); }
        }
        event->setDropAction (Qt::CopyAction);
        event->accept ();
        if (!paths.isEmpty ()) { emit strip->filesDropped (paths); }
    }

    private:
    // A drag that started in this program is not a file drop (source is not null)
    static bool isFileDrop (const QDropEvent *event)
    {
        return event->source () == nullptr && event->mimeData ()->hasUrls ();
    }

    Filmstrip *strip;
};

Filmstrip::Filmstrip (QWidget *parent) : QDockWidget (parent)
{
    setObjectName ("filmstrip");
    // A fixed strip: no title bar, cannot be moved or floated by the user
    setFeatures (QDockWidget::NoDockWidgetFeatures);
    setTitleBarWidget (new QWidget (this));

    list = new FilmstripList (this);
    list->setViewMode (QListView::IconMode);
    list->setFlow (QListView::LeftToRight);
    list->setWrapping (false);
    list->setMovement (QListView::Static);
    // Thumbnails can be dragged out, and files can be dropped in. See FilmstripList.
    list->setDragDropMode (QAbstractItemView::DragDrop);
    // setMovement (Static) turned drops off on the viewport, and the drag and drop mode does not turn them on again
    list->viewport ()->setAcceptDrops (true);
    list->setUniformItemSizes (true);
    list->setIconSize (QSize (thumbnailSize, thumbnailSize));
    list->setGridSize (QSize (thumbnailSize + 12, thumbnailSize + 8));
    list->setVerticalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
    list->setFixedHeight (thumbnailSize + 8 + list->horizontalScrollBar ()->sizeHint ().height () + 6);
    // The arrow keys must stay with the image view
    list->setFocusPolicy (Qt::NoFocus);
    list->setContextMenuPolicy (Qt::CustomContextMenu);
    setWidget (list);

    placeholderIcon = LXDG::findIcon ("image-x-generic", "");

    connect (list, &QListWidget::itemClicked, this, [this] (QListWidgetItem *item) {
        emit pathActivated (item->data (Qt::UserRole).toString ());
    });
    connect (list, &QWidget::customContextMenuRequested, this, [this] (const QPoint &position) {
        if (contextMenu != nullptr) { contextMenu->exec (list->viewport ()->mapToGlobal (position)); }
    });
    // Scrolling changes which thumbnails are needed first
    connect (list->horizontalScrollBar (), &QScrollBar::valueChanged, this, &Filmstrip::loadNextThumbnail);
}

Filmstrip::~Filmstrip ()
{
    // A running decode reports back to this object, so wait for it
    QThreadPool::globalInstance ()->waitForDone ();
}

void Filmstrip::showEvent (QShowEvent *event)
{
    QDockWidget::showEvent (event);
    // Queued, so the list has its final size when the visible items are picked
    QMetaObject::invokeMethod (this, &Filmstrip::loadNextThumbnail, Qt::QueuedConnection);
}

void Filmstrip::setContextMenu (QMenu *menu)
{
    contextMenu = menu;
}

void Filmstrip::setPaths (const QStringList &paths)
{
    const QString currentPath = list->currentItem () == nullptr ? QString () : list->currentItem ()->data (Qt::UserRole).toString ();

    // Forget thumbnails of files that left the list. The others are reused.
    const QSet<QString> pathSet (paths.begin (), paths.end ());
    for (auto entry = thumbnails.begin (); entry != thumbnails.end ();)
    {
        if (pathSet.contains (entry.key ())) { ++entry; }
        else { entry = thumbnails.erase (entry); }
    }

    list->clear ();
    for (const QString &path : paths)
    {
        QListWidgetItem *item = new QListWidgetItem (thumbnails.value (path, placeholderIcon), QString ());
        item->setData (Qt::UserRole, path);
        item->setToolTip (QFileInfo (path).fileName ());
        item->setSizeHint (list->gridSize ());
        list->addItem (item);
    }
    setCurrentPath (currentPath);
    loadNextThumbnail ();
}

void Filmstrip::setCurrentPath (const QString &path)
{
    shownPath = path;
    QListWidgetItem *item = itemForPath (path);
    if (item == nullptr) { return; }
    list->setCurrentItem (item);
    list->scrollToItem (item, QAbstractItemView::PositionAtCenter);
}

void Filmstrip::refreshThumbnail (const QString &path)
{
    thumbnails.remove (path);
    QListWidgetItem *item = itemForPath (path);
    if (item != nullptr) { item->setIcon (placeholderIcon); }
    loadNextThumbnail ();
}

QListWidgetItem *Filmstrip::itemForPath (const QString &path) const
{
    for (int row = 0; row < list->count (); row++)
    {
        if (list->item (row)->data (Qt::UserRole).toString () == path) { return list->item (row); }
    }
    return nullptr;
}

void Filmstrip::loadNextThumbnail ()
{
    // Nothing is decoded while the strip is hidden. showEvent starts the loading again.
    if (isLoading || !isVisible ()) { return; }

    // Visible items first, then the rest in list order
    QString nextPath;
    const QRect visibleArea = list->viewport ()->rect ();
    for (int row = 0; row < list->count (); row++)
    {
        const QString path = list->item (row)->data (Qt::UserRole).toString ();
        if (thumbnails.contains (path)) { continue; }
        if (list->visualItemRect (list->item (row)).intersects (visibleArea))
        {
            nextPath = path;
            break;
        }
        if (nextPath.isEmpty ()) { nextPath = path; }
    }
    if (nextPath.isEmpty ()) { return; }

    isLoading = true;
    const int size = thumbnailSize;
    QPointer<Filmstrip> strip (this);
    QThreadPool::globalInstance ()->start ([strip, nextPath, size] () {
        const QImage image = Filmstrip::readThumbnail (nextPath, size);
        // Back to the GUI thread
        QMetaObject::invokeMethod (qApp, [strip, nextPath, image] () {
            if (strip != nullptr) { strip->thumbnailReady (nextPath, image); }
        }, Qt::QueuedConnection);
    });
}

void Filmstrip::thumbnailReady (const QString &path, const QImage &image)
{
    isLoading = false;
    // A file that cannot be decoded keeps the placeholder and is not tried again
    const QIcon icon = image.isNull () ? placeholderIcon : QIcon (QPixmap::fromImage (image));
    QListWidgetItem *item = itemForPath (path);
    if (item != nullptr)
    {
        thumbnails.insert (path, icon);
        item->setIcon (icon);
    }
    loadNextThumbnail ();
}

QImage Filmstrip::readThumbnail (const QString &path, int size)
{
    QImageReader reader (path);
    reader.setAutoTransform (true);
    // Asking the decoder for a small image is much faster than scaling a full one (jpg most of all)
    const QSize fullSize = reader.size ();
    if (fullSize.isValid ())
    {
        reader.setScaledSize (fullSize.scaled (size, size, Qt::KeepAspectRatio));
    }
    QImage image = reader.read ();
    if (!image.isNull () && (image.width () > size || image.height () > size))
    {
        image = image.scaled (size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return image;
}
