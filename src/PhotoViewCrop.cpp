//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
// The crop selection of PhotoView. The preset mode follows the approach of wallpaper-maker:
// a fixed frame on the screen, and the image is moved and zoomed under it.
#include "PhotoView.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>

void PhotoView::startCrop (const QSize &presetSize)
{
    cropPresetSize = presetSize;
    freeRect = QRectF ();
    dragAction = DragNone;
    if (presetSize.isEmpty ())
    {
        cropMode = CropFree;
        setDragMode (NoDrag);
        viewport ()->setCursor (Qt::CrossCursor);
        setSceneRect (QRectF ());
        setHorizontalScrollBarPolicy (Qt::ScrollBarAsNeeded);
        setVerticalScrollBarPolicy (Qt::ScrollBarAsNeeded);
    }
    else
    {
        cropMode = CropPreset;
        setDragMode (ScrollHandDrag);
        // Room around the image, so every part of it can be moved under the frame
        const QRectF imageRect = scene ()->sceneRect ();
        setSceneRect (imageRect.adjusted (-imageRect.width (), -imageRect.height (), imageRect.width (), imageRect.height ()));
        // The image is moved by dragging. Scroll bars would change the size of the viewport,
        // and with it the frame, whenever they appear or disappear.
        setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
        fillPresetFrame ();
        // Once more after pending layout changes (the crop bar, the scroll bars) have changed the viewport
        QTimer::singleShot (0, this, &PhotoView::fillPresetFrame);
    }
    // The overlay is painted over the whole viewport, so scrolling must repaint all of it
    setViewportUpdateMode (FullViewportUpdate);
    viewport ()->update ();
}

void PhotoView::fillPresetFrame ()
{
    // The image fills the frame, centered. This is the largest possible crop for the preset.
    if (cropMode != CropPreset) { return; }
    const QRectF imageRect = scene ()->sceneRect ();
    const QRect frame = presetFrame ();
    QSizeF shownSize = imageRect.size ();
    if (rotationDegrees % 180 != 0) { shownSize.transpose (); }
    if (shownSize.isEmpty () || frame.isEmpty ()) { return; }

    const double fillZoom = qMax (frame.width () / shownSize.width (), frame.height () / shownSize.height ());
    resetTransform ();
    rotate (rotationDegrees);
    scale (fillZoom, fillZoom);
    centerOn (imageRect.center ());
    isFit = false;
    emit zoomChanged (zoomFactor ());
}

void PhotoView::stopCrop ()
{
    if (cropMode == CropOff) { return; }
    cropMode = CropOff;
    setHorizontalScrollBarPolicy (Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy (Qt::ScrollBarAsNeeded);
    freeRect = QRectF ();
    dragAction = DragNone;
    setDragMode (ScrollHandDrag);
    viewport ()->unsetCursor ();
    setSceneRect (QRectF ()); // back to the rectangle of the scene
    setViewportUpdateMode (BoundingRectViewportUpdate);
    viewport ()->update ();
}

QRect PhotoView::presetFrame () const
{
    // The largest frame with the preset aspect ratio that fits the viewport with a margin
    const QRect area = viewport ()->rect ().adjusted (20, 20, -20, -20);
    QRect frame (QPoint (0, 0), cropPresetSize.scaled (area.size (), Qt::KeepAspectRatio));
    frame.moveCenter (area.center ());
    return frame;
}

QRect PhotoView::freeFrame () const
{
    if (freeRect.isEmpty ()) { return QRect (); }
    return mapFromScene (freeRect).boundingRect ();
}

QPointF PhotoView::clampToImage (const QPointF &scenePosition) const
{
    const QRectF imageRect = scene ()->sceneRect ();
    return QPointF (qBound (imageRect.left (), scenePosition.x (), imageRect.right ()),
                    qBound (imageRect.top (), scenePosition.y (), imageRect.bottom ()));
}

QRect PhotoView::cropRect () const
{
    QRectF sceneArea;
    if (cropMode == CropPreset) { sceneArea = mapToScene (presetFrame ()).boundingRect (); }
    else if (cropMode == CropFree) { sceneArea = freeRect; }
    if (sceneArea.isEmpty ()) { return QRect (); }

    // Scene coordinates are pixels of the unrotated image. The caller works with the image as displayed.
    const QSize imageSize = scene ()->sceneRect ().size ().toSize ();
    const QTransform toDisplayed = QImage::trueMatrix (QTransform ().rotate (rotationDegrees), imageSize.width (), imageSize.height ());
    return toDisplayed.mapRect (sceneArea).toRect ();
}

void PhotoView::cropPress (QMouseEvent *event)
{
    const QPoint position = event->pos ();
    if (event->button () == Qt::MiddleButton)
    {
        dragAction = DragPan;
        lastPanPosition = position;
        return;
    }
    if (event->button () != Qt::LeftButton) { return; }

    const QRect frame = freeFrame ();
    if (!frame.isEmpty ())
    {
        // A press near a corner resizes the rectangle. The opposite corner stays in place.
        const QPoint corners[4] = { frame.topLeft (), frame.topRight (), frame.bottomLeft (), frame.bottomRight () };
        const QPoint opposites[4] = { frame.bottomRight (), frame.bottomLeft (), frame.topRight (), frame.topLeft () };
        for (int i = 0; i < 4; i++)
        {
            if ((position - corners[i]).manhattanLength () <= 12)
            {
                dragAction = DragCorner;
                fixedCorner = clampToImage (mapToScene (opposites[i]));
                return;
            }
        }
        if (frame.contains (position))
        {
            dragAction = DragMove;
            dragStartScene = mapToScene (position);
            dragStartRect = freeRect;
            return;
        }
    }
    dragAction = DragNew;
    fixedCorner = clampToImage (mapToScene (position));
    freeRect = QRectF ();
    viewport ()->update ();
}

void PhotoView::cropMove (QMouseEvent *event)
{
    const QPoint position = event->pos ();
    if (dragAction == DragPan)
    {
        const QPoint delta = position - lastPanPosition;
        lastPanPosition = position;
        horizontalScrollBar ()->setValue (horizontalScrollBar ()->value () - delta.x ());
        verticalScrollBar ()->setValue (verticalScrollBar ()->value () - delta.y ());
        return;
    }
    if (dragAction == DragNew || dragAction == DragCorner)
    {
        freeRect = QRectF (fixedCorner, clampToImage (mapToScene (position))).normalized ();
    }
    else if (dragAction == DragMove)
    {
        // Move the rectangle, but keep all of it on the image
        const QRectF imageRect = scene ()->sceneRect ();
        QRectF moved = dragStartRect.translated (mapToScene (position) - dragStartScene);
        if (moved.left () < imageRect.left ()) { moved.moveLeft (imageRect.left ()); }
        if (moved.top () < imageRect.top ()) { moved.moveTop (imageRect.top ()); }
        if (moved.right () > imageRect.right ()) { moved.moveRight (imageRect.right ()); }
        if (moved.bottom () > imageRect.bottom ()) { moved.moveBottom (imageRect.bottom ()); }
        freeRect = moved;
    }
    else
    {
        return;
    }
    viewport ()->update ();
    emit cropChanged ();
}

void PhotoView::cropRelease (QMouseEvent *)
{
    if (dragAction == DragNone) { return; }
    const bool wasPan = (dragAction == DragPan);
    dragAction = DragNone;
    if (wasPan) { return; }
    // A selection smaller than one pixel is no selection
    if (freeRect.width () < 1 || freeRect.height () < 1) { freeRect = QRectF (); }
    viewport ()->update ();
    emit cropChanged ();
}

void PhotoView::paintEvent (QPaintEvent *event)
{
    QGraphicsView::paintEvent (event);
    if (cropMode == CropOff) { return; }
    const QRect frame = (cropMode == CropPreset) ? presetFrame () : freeFrame ();
    if (frame.isEmpty ()) { return; }

    QPainter painter (viewport ());
    // Everything outside the selection is dimmed
    QPainterPath outside;
    outside.addRect (viewport ()->rect ());
    QPainterPath inside;
    inside.addRect (frame);
    painter.fillPath (outside.subtracted (inside), QColor (0, 0, 0, 140));
    painter.setPen (QPen (Qt::white, 2));
    painter.drawRect (frame);

    if (cropMode == CropFree)
    {
        // Corner handles
        const QPoint corners[4] = { frame.topLeft (), frame.topRight (), frame.bottomLeft (), frame.bottomRight () };
        for (const QPoint &corner : corners)
        {
            painter.fillRect (QRect (corner - QPoint (4, 4), QSize (9, 9)), Qt::white);
        }
    }
}
