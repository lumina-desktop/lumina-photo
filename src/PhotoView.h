#pragma once

#include <QGraphicsView>
#include <QEvent>
#include <QTimer>

class PhotoView : public QGraphicsView
{
    Q_OBJECT
    public:
        PhotoView (QWidget *parent = nullptr);
        void zoomNormal ();
        void zoomFit ();
        void zoomIn ();
        void zoomOut ();
        double zoomFactor () const; // 1.0 means one image pixel per screen pixel
        void setZoom (double factor); // set an exact zoom factor, the image is then not "fit"
        bool isFitted () const;       // true while the image is shown as "fit to window"
        double minimumZoom () const;
        double maximumZoom () const;
        // The wheel with one modifier key zooms in small steps, with the other it changes the image.
        // Not swapped: Ctrl is the fine zoom and Alt changes the image. Swapped: the opposite.
        void setWheelModifiersSwapped (bool swapped);
        void setBackgroundColor (const QColor &color); // an invalid color means the theme color
        // Rotation of the view in degrees clockwise (0, 90, 180, 270). The image data is not changed.
        void setRotation (int degrees);
        int rotation () const;

        // Crop selection. An empty preset size starts free form mode: the user drags a rectangle
        // on the image (left button), pans with the middle button. A preset size starts preset mode:
        // a fixed frame with that aspect ratio is shown and the user moves and zooms the image under it.
        void startCrop (const QSize &presetSize);
        void stopCrop ();
        // The selected area in pixels of the image as displayed (rotation applied). It can reach
        // beyond the image in preset mode. Empty when nothing is selected.
        QRect cropRect () const;

    protected:
        bool eventFilter (QObject *, QEvent *event) override;
        void mousePressEvent (QMouseEvent *event) override;
        void mouseMoveEvent (QMouseEvent *event) override;
        void mouseReleaseEvent (QMouseEvent *event) override;
        void paintEvent (QPaintEvent *event) override;
        void mouseDoubleClickEvent (QMouseEvent *event) override;
        void keyPressEvent (QKeyEvent *event) override;
        void resizeEvent (QResizeEvent *event) override;

    private:
        const double scaleFactor = 1.25;
        const double invScaleFactor = 1 / 1.25;
        const double fineScaleFactor = 1.05; // one step of the fine zoom
        const double minZoom = 0.02;
        const double maxZoom = 40.0;
        bool isFit = false;
        bool wheelModifiersSwapped = false;
        // Multiplies the zoom by the step. Does nothing when the result is out of the zoom limits.
        void zoomBy (double step);
        int rotationDegrees = 0;

        // Crop state. The mouse has one meaning per mode: view (pan, click), preset (pan), free form (edit rectangle).
        enum CropMode { CropOff, CropPreset, CropFree };
        enum DragAction { DragNone, DragNew, DragMove, DragCorner, DragPan };
        CropMode cropMode = CropOff;
        QSize cropPresetSize;
        QRectF freeRect; // free form selection in scene coordinates (pixels of the unrotated image)
        DragAction dragAction = DragNone;
        QPointF fixedCorner;    // scene position of the corner that stays in place while dragging
        QPointF dragStartScene; // where a move of the rectangle started
        QRectF dragStartRect;
        QPoint lastPanPosition;
        void fillPresetFrame ();
        void cropPress (QMouseEvent *event);
        void cropMove (QMouseEvent *event);
        void cropRelease (QMouseEvent *event);
        QRect presetFrame () const;      // viewport coordinates
        QRect freeFrame () const;        // viewport coordinates
        QPointF clampToImage (const QPointF &scenePosition) const;

        // Telling a click apart from a drag and from a double click
        QPoint pressPosition;
        // True between a press and a release when a mouse move starts a drag of the image
        // to another application, and does not pan
        bool dragOutArmed = false;
        bool doubleClicked = false;
        QTimer clickTimer;

    signals:
        void nextImage ();
        void prevImage ();
        void clicked (); // single left click without a drag
        void dragOutRequested (); // the user started to drag the image out of the window
        void zoomChanged (double factor);
        void rotationChanged (int degrees);
        void cropChanged (); // the free form selection changed
};
