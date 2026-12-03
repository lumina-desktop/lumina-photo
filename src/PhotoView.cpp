
#include "PhotoView.h"
#include <QApplication>
#include <QDebug>
#include <QKeyEvent>
#include <QScrollBar>
#include <QWheelEvent>
#include <cmath>

PhotoView::PhotoView (QWidget *parent) : QGraphicsView (parent)
{
    setCacheMode (CacheBackground);
    setViewportUpdateMode (BoundingRectViewportUpdate);
    setRenderHint (QPainter::Antialiasing);
    setRenderHint (QPainter::SmoothPixmapTransform);
    setTransformationAnchor (AnchorUnderMouse);
    // Click and drag pans the image
    setDragMode (ScrollHandDrag);
    //Wheel events go to the viewport - the filter was never installed, so wheel zoom/navigation was dead code
    viewport ()->installEventFilter (this);

    // A click is reported after the double click interval, so a double click can cancel it
    clickTimer.setSingleShot (true);
    clickTimer.setInterval (QApplication::doubleClickInterval ());
    connect (&clickTimer, &QTimer::timeout, this, &PhotoView::clicked);
}

double PhotoView::zoomFactor () const
{
    // Length of the transformed x unit vector. Stays correct when the view is rotated.
    return std::hypot (transform ().m11 (), transform ().m12 ());
}

void PhotoView::setBackgroundColor (const QColor &color)
{
    setBackgroundBrush (color.isValid () ? QBrush (color) : QBrush (Qt::NoBrush));
    // The background is cached (CacheBackground), so the cache must be dropped
    resetCachedContent ();
    viewport ()->update ();
}

void PhotoView::zoomBy (double step)
{
    const double newZoom = zoomFactor () * step;
    if (newZoom > maxZoom || newZoom < minZoom) { return; }
    scale (step, step);
    isFit = false;
    emit zoomChanged (zoomFactor ());
}

void PhotoView::zoomIn ()
{
    zoomBy (scaleFactor);
}

void PhotoView::zoomOut ()
{
    zoomBy (invScaleFactor);
}

double PhotoView::minimumZoom () const
{
    return minZoom;
}

double PhotoView::maximumZoom () const
{
    return maxZoom;
}

void PhotoView::setWheelModifiersSwapped (bool swapped)
{
    wheelModifiersSwapped = swapped;
}

void PhotoView::setRotation (int degrees)
{
    const int newRotation = ((degrees % 360) + 360) % 360;
    if (newRotation == rotationDegrees) { return; }
    const double zoom = zoomFactor ();
    rotationDegrees = newRotation;
    resetTransform ();
    rotate (rotationDegrees);
    scale (zoom, zoom);
    // A fitted image is fitted again, since width and height may have changed places
    if (isFit) { zoomFit (); }
    emit rotationChanged (rotationDegrees);
}

int PhotoView::rotation () const
{
    return rotationDegrees;
}

void PhotoView::zoomNormal ()
{
    resetTransform ();
    rotate (rotationDegrees);
    isFit = false;
    emit zoomChanged (zoomFactor ());
}

void PhotoView::setZoom (double factor)
{
    const double zoom = qBound (minZoom, factor, maxZoom);
    resetTransform ();
    rotate (rotationDegrees);
    scale (zoom, zoom);
    isFit = false;
    emit zoomChanged (zoomFactor ());
}

bool PhotoView::isFitted () const
{
    return isFit;
}

void PhotoView::zoomFit ()
{
    // The image rectangle of the scene. The view's own scene rectangle is larger during a preset crop.
    fitInView (scene ()->sceneRect (), Qt::KeepAspectRatio);
    isFit = true;
    emit zoomChanged (zoomFactor ());
}

bool PhotoView::eventFilter (QObject *, QEvent *event)
{
    if (event->type () == QEvent::Wheel)
    {
        QWheelEvent *wheel_event = static_cast<QWheelEvent *> (event);
        const Qt::KeyboardModifiers modifiers = wheel_event->modifiers ();
        int delta = wheel_event->angleDelta ().y ();
        // Qt changes a vertical wheel turn into a horizontal turn while Alt is held on some platforms
        if (delta == 0 && modifiers.testFlag (Qt::AltModifier)) { delta = wheel_event->angleDelta ().x (); }
        if (delta == 0) { return false; }
        const Qt::KeyboardModifier fineZoomModifier = wheelModifiersSwapped ? Qt::AltModifier : Qt::ControlModifier;
        const Qt::KeyboardModifier imageModifier = wheelModifiersSwapped ? Qt::ControlModifier : Qt::AltModifier;
        if (modifiers == imageModifier)
        {
            if (delta > 0) { emit nextImage (); }
            else { emit prevImage (); }
        }
        else if (modifiers == fineZoomModifier)
        {
            if (delta > 0) { zoomBy (fineScaleFactor); }
            else { zoomBy (1 / fineScaleFactor); }
        }
        else
        {
            if (delta > 0) { zoomIn (); }
            else { zoomOut (); }
        }
        return true;
    }

    return false;
}

void PhotoView::mousePressEvent (QMouseEvent *event)
{
    if (cropMode == CropFree)
    {
        cropPress (event);
        return;
    }
    if (event->button () == Qt::LeftButton)
    {
        pressPosition = event->pos ();
        // A drag pans when the image is larger than the view. When the image fits, there is nothing
        // to pan, thus a drag moves the image out of the window. Ctrl always selects the drag out.
        const bool canPan = horizontalScrollBar ()->maximum () > horizontalScrollBar ()->minimum ()
                            || verticalScrollBar ()->maximum () > verticalScrollBar ()->minimum ();
        const bool controlHeld = event->modifiers ().testFlag (Qt::ControlModifier);
        if (cropMode == CropOff && (controlHeld || !canPan))
        {
            // The press is not given to the view, because the view must not start to pan
            dragOutArmed = true;
            return;
        }
    }
    QGraphicsView::mousePressEvent (event);
}

void PhotoView::mouseMoveEvent (QMouseEvent *event)
{
    if (cropMode == CropFree)
    {
        cropMove (event);
        return;
    }
    if (dragOutArmed)
    {
        if ((event->pos () - pressPosition).manhattanLength () >= QApplication::startDragDistance ())
        {
            // The drag takes the mouse until the drop, thus no release event comes to this view
            dragOutArmed = false;
            emit dragOutRequested ();
        }
        return;
    }
    QGraphicsView::mouseMoveEvent (event);
}

void PhotoView::mouseReleaseEvent (QMouseEvent *event)
{
    if (cropMode == CropFree)
    {
        cropRelease (event);
        return;
    }
    // The view did not get the press of an armed drag out, thus it does not get the release
    if (dragOutArmed) { dragOutArmed = false; }
    else { QGraphicsView::mouseReleaseEvent (event); }
    // While cropping, a click has no meaning (it must not pause an animation)
    if (cropMode != CropOff) { return; }
    if (event->button () != Qt::LeftButton) { return; }
    if (doubleClicked)
    {
        // This is the release of the second click of a double click
        doubleClicked = false;
        return;
    }
    const int moved = (event->pos () - pressPosition).manhattanLength ();
    if (moved < QApplication::startDragDistance ())
    {
        clickTimer.start ();
    }
}

void PhotoView::mouseDoubleClickEvent (QMouseEvent *event)
{
    if (cropMode != CropOff) { return; } // the zoom must not jump while a crop is set up
    if (event->button () == Qt::LeftButton)
    {
        clickTimer.stop ();
        doubleClicked = true;
        if (isFit)
            zoomNormal ();
        else
            zoomFit ();
    }
}

void PhotoView::keyPressEvent (QKeyEvent *event)
{
    // Left and right always change the photo. Without this the view would scroll the image.
    if (event->key () == Qt::Key_Left)
    {
        emit prevImage ();
    }
    else if (event->key () == Qt::Key_Right)
    {
        emit nextImage ();
    }
    else
    {
        QGraphicsView::keyPressEvent (event);
    }
}

void PhotoView::resizeEvent (QResizeEvent *event)
{
    QGraphicsView::resizeEvent (event);
    // An image shown as "fit" keeps fitting when the window size changes
    if (isFit) { zoomFit (); }
}
