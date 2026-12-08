//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2018, Loïc Bartoletti
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#include "mainUI.h"
#include "SettingsDialog.h"
#include "ui_mainUI.h"
#include <QDebug>

#include <LUtils.h>
#include <LuminaXDG.h>
#include <QDesktopServices>
#include <QFileDialog>
#include <QGraphicsPixmapItem>
#include <QImageReader>
#include <QImageWriter>
#include <QComboBox>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QScrollBar>
#include <QStatusBar>
#include <QTimer>
#include <QInputDialog>
#include <QLayout>
#include <QScreen>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QToolButton>
#include <QMovie>
#include <QUrl>

#include <QtPrintSupport>
#include <cmath>

MainUI::MainUI () : QMainWindow (), ui (new Ui::MainUI ())
{
    settings = LUtils::openSettings ("lumina-desktop", "lumina-photo", this);
    ppath = settings->value ("previous-path", QDir::homePath ()).toString ();
    pfilter = settings->value ("previous-filter", "image/jpeg").toString ();

    ui->setupUi (this);
    // Any special UI changes

    // Qt refuses images that need more than 256 MB by default (about 64 megapixels)
    QImageReader::setAllocationLimit (2048);

    graphicsScene = new QGraphicsScene (this);
    ui->photoView->setScene (graphicsScene);
    // The view must not accept drops. A graphics view sends a drop to its scene, which rejects it.
    // Without drops on the view, the drop goes to this window (dropEvent).
    ui->photoView->setAcceptDrops (false);
    ui->photoView->viewport ()->setAcceptDrops (false);
    setAcceptDrops (true);
    // One pixmap item for the whole run. Loading an image replaces its pixmap.
    pixmapItem = graphicsScene->addPixmap (QPixmap ());
    pixmapItem->setTransformationMode (Qt::SmoothTransformation);

    photoList = new PhotoList (this);
    filmstrip = new Filmstrip (this);
    filmstrip->hide (); // shown by its toggle action, the dock area is set in applySettings
    metadataPanel = new MetadataPanel (this);
    addDockWidget (Qt::RightDockWidgetArea, metadataPanel);
    metadataPanel->hide ();
    // The edit panel is at the right edge of the window, on the right side of the metadata panel.
    // It always starts hidden.
    editPanel = new EditPanel (this);
    addDockWidget (Qt::RightDockWidgetArea, editPanel);
    splitDockWidget (metadataPanel, editPanel, Qt::Horizontal);
    editPanel->hide ();
    editPanel->setToolActions ({ ui->action_Rotate_Left, ui->action_Rotate_Right, ui->action_Save_Rotation, ui->action_Crop });
    // The directory panel is at the left edge of the window. It always starts hidden.
    directoryPanel = new DirectoryPanel (this);
    addDockWidget (Qt::LeftDockWidgetArea, directoryPanel);
    directoryPanel->hide ();
    previewTimer.setSingleShot (true);
    previewTimer.setInterval (30);

    setupOpenWithMenu ();
    setupSortMenu ();
    setupCropBar ();
    setupStatusBar ();
    setupConnections ();
    setupIcons ();
    setupFilters ();
    applySettings ();
    addActionsToWindow ();
    ui->action_Filmstrip->setChecked (settings->value ("filmstrip-visible", false).toBool ());
    ui->action_Metadata->setChecked (settings->value ("metadata-visible", false).toBool ());
    ui->action_Refresh->setChecked (settings->value ("auto-refresh", false).toBool ());
    ui->action_Lock_View->setChecked (settings->value ("lock-view", false).toBool ());
    listChanged (); // sets the enabled state of the actions for the empty list
}

void MainUI::setupOpenWithMenu ()
{
    openWithMenu = new QMenu (tr ("Open &With"), this);
    openWithMenu->setIcon (LXDG::findIcon ("document-open", ""));
    ui->menuFile->insertMenu (ui->action_Save_as, openWithMenu);
    // The same menu as a toolbar button
    ui->toolBar->addAction (openWithMenu->menuAction ());
    QToolButton *button = qobject_cast<QToolButton *> (ui->toolBar->widgetForAction (openWithMenu->menuAction ()));
    if (button != nullptr) { button->setPopupMode (QToolButton::InstantPopup); }
    // The toggles of the edit panel and of the directory panel are the next buttons
    ui->toolBar->addAction (ui->action_Edit_Panel);
    ui->toolBar->addAction (ui->action_Directory_Tree);
    ui->toolBar->addAction (ui->action_Filmstrip);
    ui->toolBar->addAction (ui->action_Metadata);

    // The list depends on the type of the current file, so it is built each time the menu opens
    connect (openWithMenu, &QMenu::aboutToShow, this, &MainUI::fillOpenWithMenu);
    connect (openWithMenu, &QMenu::triggered, this, &MainUI::openWith);
}

void MainUI::fillOpenWithMenu ()
{
    openWithMenu->clear ();
    const QString path = photoList->currentPath ();
    if (!path.isEmpty ())
    {
        const QString mimeType = QMimeDatabase ().mimeTypeForFile (path).name ();
        // The default application first, then the others
        QStringList desktopFiles;
        const QString defaultApp = LXDG::findDefaultAppForMime (mimeType);
        if (!defaultApp.isEmpty ()) { desktopFiles << defaultApp; }
        desktopFiles << LXDG::findAvailableAppsForMime (mimeType);

        QStringList listed;
        for (const QString &desktopFile : desktopFiles)
        {
            XDGDesktop desktop (desktopFile);
            if (!desktop.isValid () || desktop.type != XDGDesktop::APP) { continue; }
            // The same application can be found under several paths, so the file name identifies it
            const QString desktopName = QFileInfo (desktop.filePath).fileName ();
            if (listed.contains (desktopName)) { continue; }
            if (desktopName == "lumina-photo.desktop") { continue; } // this program
            listed << desktopName;
            QAction *action = openWithMenu->addAction (LXDG::findIcon (desktop.icon, "application-x-executable"), desktop.name);
            action->setData (desktop.filePath);
        }
    }
    if (openWithMenu->isEmpty ())
    {
        QAction *noneAction = openWithMenu->addAction (tr ("No application found"));
        noneAction->setEnabled (false);
    }
}

void MainUI::openWith (QAction *action)
{
    const QString desktopFile = action->data ().toString ();
    const QString path = photoList->currentPath ();
    if (desktopFile.isEmpty () || path.isEmpty ()) { return; }

    XDGDesktop desktop (desktopFile);
    const QString command = desktop.generateExec (QStringList () << path);
    if (command.isEmpty () || !LUtils::startDetached (command))
    {
        statusBar ()->showMessage (tr ("Cannot start %1").arg (desktop.name), 5000);
    }
}

void MainUI::metadataToggled (bool enabled)
{
    settings->setValue ("metadata-visible", enabled);
    metadataPanel->setVisible (enabled && !isFullScreen ());
}

void MainUI::directoryPanelToggled (bool enabled)
{
    // In full screen the panel stays hidden. It returns when full screen is left.
    updateDirectoryPanel ();
    directoryPanel->slide (enabled && !isFullScreen (), true);
}

void MainUI::directoryActivated (const QString &directoryPath)
{
    // Latest image mode shows the newest image of the new directory
    openDirectory (directoryPath);
    if (photoList->count () == 0)
    {
        statusBar ()->showMessage (tr ("No images in %1").arg (QDir::toNativeSeparators (directoryPath)), 5000);
    }
}

void MainUI::updateDirectoryPanel ()
{
    // The directory of the current image. Without an image, the open directory.
    const QString path = photoList->currentPath ();
    directoryPanel->setDirectory (path.isEmpty () ? photoList->directory () : QFileInfo (path).absolutePath ());
}

void MainUI::setupSortMenu ()
{
    sortMenu = new QMenu (tr ("Sort &by"), this);
    sortKeyGroup = new QActionGroup (this);
    const QString savedKey = settings->value ("sort-key", "name").toString ();

    // The settings name of each key is kept in the action data
    const QList<QPair<QString, QString>> keys = {
        { "name", tr ("&Name") }, { "created", tr ("Date &created") }, { "date", tr ("&Date modified") },
        { "size", tr ("&Size") }, { "type", tr ("&Type") }
    };
    for (const QPair<QString, QString> &key : keys)
    {
        QAction *action = sortMenu->addAction (key.second);
        action->setCheckable (true);
        action->setData (key.first);
        action->setChecked (key.first == savedKey);
        sortKeyGroup->addAction (action);
    }
    if (sortKeyGroup->checkedAction () == nullptr) { sortKeyGroup->actions ().first ()->setChecked (true); }

    sortMenu->addSeparator ();
    sortDescendingAction = sortMenu->addAction (tr ("D&escending"));
    sortDescendingAction->setCheckable (true);
    sortDescendingAction->setChecked (settings->value ("sort-order", "ascending").toString () == "descending");

    ui->menuView->insertMenu (ui->action_Filmstrip, sortMenu);
    filmstrip->setContextMenu (sortMenu);

    // The same choice as a combo box at the right end of the toolbar.
    // The entries of the combo box are in the same sequence as the actions of the menu.
    QWidget *spacer = new QWidget (this);
    spacer->setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Preferred);
    ui->toolBar->addWidget (spacer);
    ui->toolBar->addWidget (new QLabel (tr ("Sort by:"), this));
    sortBox = new QComboBox (this);
    for (const QAction *action : sortKeyGroup->actions ())
    {
        sortBox->addItem (action->text ().remove ('&'));
    }
    // The combo box must not take the keyboard focus, because the arrow keys change the image
    sortBox->setFocusPolicy (Qt::NoFocus);
    sortBox->setToolTip (tr ("Order of the images"));
    ui->toolBar->addWidget (sortBox);
    sortDescendingAction->setIcon (LXDG::findIcon ("view-sort-descending", "go-down"));
    ui->toolBar->addAction (sortDescendingAction);

    connect (sortBox, &QComboBox::activated, this, [this] (int index) {
        sortKeyGroup->actions ().at (index)->setChecked (true);
        sortChanged ();
    });
    connect (sortKeyGroup, &QActionGroup::triggered, this, &MainUI::sortChanged);
    connect (sortDescendingAction, &QAction::triggered, this, &MainUI::sortChanged);
    sortChanged ();
}

void MainUI::sortChanged ()
{
    const QString keyName = sortKeyGroup->checkedAction ()->data ().toString ();
    PhotoList::SortKey key = PhotoList::SortName;
    if (keyName == "date") { key = PhotoList::SortDate; }
    else if (keyName == "created") { key = PhotoList::SortCreated; }
    else if (keyName == "size") { key = PhotoList::SortSize; }
    else if (keyName == "type") { key = PhotoList::SortType; }
    const bool descending = sortDescendingAction->isChecked ();
    sortBox->setCurrentIndex (sortKeyGroup->actions ().indexOf (sortKeyGroup->checkedAction ()));

    settings->setValue ("sort-key", keyName);
    settings->setValue ("sort-order", descending ? "descending" : "ascending");
    photoList->setSort (key, descending ? Qt::DescendingOrder : Qt::AscendingOrder);
}

void MainUI::listChanged ()
{
    filmstrip->setPaths (photoList->paths ());
    filmstrip->setCurrentPath (photoList->currentPath ());
    updateDirectoryPanel ();
    updateStatus ();
    // Both need a directory. An explicit list of files has none.
    ui->action_Refresh->setEnabled (photoList->hasDirectory ());
    ui->action_Latest_Image->setEnabled (photoList->hasDirectory ());
    showLatest ();
}

void MainUI::updatePolling ()
{
    // Latest image mode needs the directory poll even when the refresh toggle is off
    photoList->setPolling (ui->action_Refresh->isChecked () || ui->action_Latest_Image->isChecked ());
}

void MainUI::refreshToggled (bool enabled)
{
    settings->setValue ("auto-refresh", enabled);
    updatePolling ();
    if (enabled) { photoList->rescan (); }
}

void MainUI::slideshowToggled (bool enabled)
{
    if (enabled)
    {
        ui->action_Latest_Image->setChecked (false);
        slideshowTimer.start ();
    }
    else
    {
        slideshowTimer.stop ();
    }
}

void MainUI::slideshowStep ()
{
    if (photoList->count () < 2) { return; }
    // next () continues with the first image after the last image
    photoList->next ();
}

void MainUI::latestToggled (bool enabled)
{
    if (enabled)
    {
        ui->action_Slideshow->setChecked (false);
        latestTimer.start ();
    }
    else
    {
        latestTimer.stop ();
    }
    updatePolling ();
    if (enabled)
    {
        photoList->rescan ();
        showLatest ();
    }
}

void MainUI::showLatest ()
{
    if (!ui->action_Latest_Image->isChecked ()) { return; }
    const QString newestPath = photoList->newestPath ();
    if (!newestPath.isEmpty () && newestPath != photoList->currentPath ())
    {
        photoList->setCurrentPath (newestPath);
    }
}

void MainUI::recheckCurrent ()
{
    // A new file is often seen while it is still being written. It is loaded again
    // when it failed to load, or when its size or time changed since it was loaded.
    const QString path = photoList->currentPath ();
    if (path.isEmpty ()) { return; }
    const QFileInfo info (path);
    if (loadFailed || info.lastModified () != loadedModified || info.size () != loadedSize)
    {
        showCurrent (path);
    }
}

void MainUI::filmstripToggled (bool enabled)
{
    settings->setValue ("filmstrip-visible", enabled);
    // In full screen the strip stays hidden. It returns when full screen is left.
    filmstrip->setVisible (enabled && !isFullScreen ());
}

void MainUI::addActionsToWindow ()
{
    const QList<QAction *> windowActions = findChildren<QAction *> (QString (), Qt::FindDirectChildrenOnly);
    for (QAction *action : windowActions)
    {
        addAction (action);
    }
}

void MainUI::showSettings ()
{
    SettingsDialog dialog (settings, this);
    if (dialog.exec () == QDialog::Accepted)
    {
        applySettings ();
    }
}

void MainUI::applySettings ()
{
    // A missing key gives an invalid color, which means the theme color
    const QString colorName = settings->value ("background-color").toString ();
    ui->photoView->setBackgroundColor (colorName.isEmpty () ? QColor () : QColor (colorName));

    slideshowTimer.setInterval (qMax (1, settings->value ("slideshow-interval", 1).toInt ()) * 1000);

    ui->photoView->setWheelModifiersSwapped (settings->value ("swap-wheel-modifiers", false).toBool ());

    const bool filmstripOnTop =(settings->value ("filmstrip-position", "bottom").toString () == "top");
    const bool filmstripShown = !filmstrip->isHidden ();
    addDockWidget (filmstripOnTop ? Qt::TopDockWidgetArea : Qt::BottomDockWidgetArea, filmstrip);
    filmstrip->setVisible (filmstripShown);
}

void MainUI::fullScreenToggled (bool enabled)
{
    if (enabled)
    {
        wasMaximized = isMaximized ();
        normalMargins = ui->gridLayout->contentsMargins ();
        ui->gridLayout->setContentsMargins (0, 0, 0, 0);
        ui->photoView->setFrameShape (QFrame::NoFrame);
        showFullScreen ();
    }
    else
    {
        ui->gridLayout->setContentsMargins (normalMargins);
        ui->photoView->setFrameShape (QFrame::StyledPanel);
        if (wasMaximized) { showMaximized (); }
        else { showNormal (); }
    }
    // Only the image is shown in full screen
    menuBar ()->setVisible (!enabled);
    ui->toolBar->setVisible (!enabled);
    statusBar ()->setVisible (!enabled);
    filmstrip->setVisible (!enabled && ui->action_Filmstrip->isChecked ());
    metadataPanel->setVisible (!enabled && ui->action_Metadata->isChecked ());
    editPanel->slide (!enabled && ui->action_Edit_Panel->isChecked (), false);
    directoryPanel->slide (!enabled && ui->action_Directory_Tree->isChecked (), false);
    // A crop needs its bar, so entering full screen ends it
    if (enabled) { ui->action_Crop->setChecked (false); }
}

void MainUI::keyPressEvent (QKeyEvent *event)
{
    if (event->key () == Qt::Key_Escape && ui->action_Full_Screen->isChecked ())
    {
        ui->action_Full_Screen->setChecked (false); // triggers fullScreenToggled
        return;
    }
    QMainWindow::keyPressEvent (event);
}

MainUI::~MainUI ()
{
}

void MainUI::loadArguments (QStringList args)
{
    QStringList imageFiles;
    for (const QString &argument : args)
    {
        if (argument.startsWith ("--")) { continue; }
        if (QFileInfo (argument).isDir ())
        {
            // A directory argument opens that directory. Other arguments are ignored.
            openDirectory (argument);
            return;
        }
        if (!QImageReader::imageFormat (argument).isEmpty ())
        {
            imageFiles.append (argument);
        }
    }
    openFiles (imageFiles);
}

void MainUI::sizeToImage ()
{
    if (actualImage.isNull ()) { return; }
    // The layout of a hidden window is not calculated, so calculate it now
    ensurePolished ();
    layout ()->activate ();
    // The parts of the window around the image: menu bar, toolbar, status bar, panels,
    // the margins of the central widget, and the frame of the view
    const QMargins margins = ui->gridLayout->contentsMargins ();
    const int frame = 2 * ui->photoView->frameWidth ();
    const QSize aroundImage = size () - centralWidget ()->size ()
                              + QSize (margins.left () + margins.right () + frame, margins.top () + margins.bottom () + frame);
    // "Fit to window" keeps a border of 2 pixels on each side of the view (QGraphicsView::fitInView).
    // With this border added, the image is shown at 100%.
    const QSize fitBorder (4, 4);
    const QSize windowSize = actualImage.size () + fitBorder + aroundImage;
    const QSize screenSize = screen ()->availableGeometry ().size ();
    if (windowSize.width () >= screenSize.width () || windowSize.height () >= screenSize.height ())
    {
        // The window is not shown yet. show () opens it maximized.
        setWindowState (Qt::WindowMaximized);
    }
    else
    {
        resize (windowSize);
    }
}

void MainUI::dragEnterEvent (QDragEnterEvent *event)
{
    // A drag that started in this window (startDragOut) is not accepted
    if (event->source () != nullptr) { return; }
    if (event->mimeData ()->hasUrls ()) { event->acceptProposedAction (); }
}

void MainUI::lockViewToggled (bool enabled)
{
    // The lock is read in loadFile. Here only the choice is saved.
    settings->setValue ("lock-view", enabled);
}

void MainUI::startDragOut ()
{
    // The file of the current image is given to the other application, not the pixels of the view.
    // A rotation that is not saved is thus not included.
    const QString path = photoList->currentPath ();
    if (path.isEmpty () || !QFileInfo::exists (path)) { return; }
    QMimeData *data = new QMimeData ();
    data->setUrls (QList<QUrl> () << QUrl::fromLocalFile (path));
    QDrag *drag = new QDrag (this);
    drag->setMimeData (data); // the drag owns the data, and Qt deletes the drag after the drop
    if (!pixmapItem->pixmap ().isNull ())
    {
        drag->setPixmap (pixmapItem->pixmap ().scaled (96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    drag->exec (Qt::CopyAction);
}

void MainUI::dropEvent (QDropEvent *event)
{
    // Dropped files are opened the same way as command line arguments:
    // one image attaches its directory, several images make the list, a directory is opened.
    QStringList paths;
    for (const QUrl &url : event->mimeData ()->urls ())
    {
        if (url.isLocalFile ()) { paths.append (url.toLocalFile ()); }
    }
    if (paths.isEmpty ()) { return; }
    event->acceptProposedAction ();
    loadArguments (paths);
    raise ();
    activateWindow ();
}

void MainUI::openFiles (const QStringList &paths)
{
    if (paths.isEmpty ()) { return; }
    // This shows the first file at once
    photoList->setFiles (paths);
    if (paths.count () == 1)
    {
        // The directory is read after the photo is on screen, so opening stays fast
        const QString filePath = paths.first ();
        QTimer::singleShot (0, this, [this, filePath] () {
            if (photoList->currentPath () == filePath && !photoList->hasDirectory ())
            {
                photoList->scanDirectory (QFileInfo (filePath).absolutePath ());
            }
        });
    }
}

void MainUI::openDirectory (const QString &directoryPath)
{
    photoList->setFiles (QStringList ());
    photoList->scanDirectory (directoryPath);
}

void MainUI::setupStatusBar ()
{
    positionLabel = new QLabel (this);
    sizeLabel = new QLabel (this);
    zoomLabel = new QLabel (this);
    statusBar ()->addPermanentWidget (positionLabel);
    statusBar ()->addPermanentWidget (sizeLabel);
    statusBar ()->addPermanentWidget (zoomLabel);

    zoomSlider = new QSlider (Qt::Horizontal, this);
    zoomSlider->setRange (0, zoomSliderSteps);
    zoomSlider->setFixedWidth (140);
    zoomSlider->setToolTip (tr ("Zoom"));
    // The slider must not take the keyboard focus, because the arrow keys change the image
    zoomSlider->setFocusPolicy (Qt::NoFocus);
    zoomSlider->setEnabled (false);
    statusBar ()->addPermanentWidget (zoomSlider);
    connect (zoomSlider, &QSlider::valueChanged, this, &MainUI::zoomSliderMoved);
}

void MainUI::zoomSliderMoved (int position)
{
    // Position 0 is the minimum zoom, the last position is the maximum zoom
    const double minimumZoom = ui->photoView->minimumZoom ();
    const double zoomRange = ui->photoView->maximumZoom () / minimumZoom;
    ui->photoView->setZoom (minimumZoom * std::pow (zoomRange, double (position) / zoomSliderSteps));
}

void MainUI::showCurrent (const QString &path)
{
    // A crop belongs to one image. Whatever changes the image ends the crop.
    ui->action_Crop->setChecked (false);
    if (path.isEmpty ())
    {
        stopMovie ();
        actualImage = QImage ();
        pixmapItem->setPixmap (QPixmap ());
        setWindowTitle (tr ("Image Viewer"));
    }
    else
    {
        const QFileInfo info (path);
        loadedModified = info.lastModified ();
        loadedSize = info.size ();
        loadFailed = !loadFile (path);
        setWindowTitle (info.fileName () + " - " + tr ("Image Viewer"));
    }
    // Moving by hand gives the new image the full slideshow interval
    if (slideshowTimer.isActive ()) { slideshowTimer.start (); }
    filmstrip->setCurrentPath (path);
    // During a slideshow only the file facts are shown, so exiftool is not started for every image
    metadataPanel->setFile (path, actualImage.size (), !slideshowTimer.isActive ());
    // The adjustments belong to one image. A new image starts with the neutral values.
    previewTimer.stop ();
    editPanel->setFile (QFileInfo (path).fileName (), !actualImage.isNull () && movie == nullptr);
    updateDirectoryPanel ();
    updateStatus ();
}

void MainUI::updateStatus ()
{
    QString positionText;
    if (photoList->count () > 0)
    {
        positionText = tr ("%1 / %2").arg (photoList->currentIndex () + 1).arg (photoList->count ());
    }
    positionLabel->setText (positionText);

    QString sizeText;
    QString zoomText;
    if (!actualImage.isNull ())
    {
        sizeText = tr ("%1 x %2").arg (actualImage.width ()).arg (actualImage.height ());
        zoomText = tr ("%1%").arg (qRound (ui->photoView->zoomFactor () * 100));
    }
    sizeLabel->setText (sizeText);
    zoomLabel->setText (zoomText);

    // The slider follows the zoom of the view. The signals are blocked, because a change
    // of the slider value must not set the zoom again.
    zoomSlider->setEnabled (!actualImage.isNull ());
    if (!actualImage.isNull ())
    {
        const double minimumZoom = ui->photoView->minimumZoom ();
        const double zoomRange = ui->photoView->maximumZoom () / minimumZoom;
        const double position = std::log (ui->photoView->zoomFactor () / minimumZoom) / std::log (zoomRange);
        zoomSlider->blockSignals (true);
        zoomSlider->setValue (qRound (position * zoomSliderSteps));
        zoomSlider->blockSignals (false);
    }
}

void MainUI::setupConnections ()
{
    connect (ui->actionZoom_In, &QAction::triggered, this, &MainUI::zoomInToggled);
    connect (ui->actionZoom_Out, &QAction::triggered, this, &MainUI::zoomOutToggled);
    connect (ui->action_Fit_to_windows, &QAction::triggered, this, &MainUI::fitZoomToggled);
    connect (ui->action_Normal_Zoom, &QAction::triggered, this, &MainUI::normalZoomToggled);
    connect (ui->action_Exit, &QAction::triggered, this, &MainUI::closeApplication);
    connect (ui->action_Open, &QAction::triggered, this, &MainUI::open);
    connect (ui->action_Save_as, &QAction::triggered, this, &MainUI::save);
    connect (ui->action_Print, &QAction::triggered, this, &MainUI::print);
    connect (ui->actionNext, &QAction::triggered, this, &MainUI::nextToggled);
    connect (ui->actionBack, &QAction::triggered, this, &MainUI::backToggled);
    connect (ui->actionFirst, &QAction::triggered, this, &MainUI::firstToggled);
    connect (ui->actionLast, &QAction::triggered, this, &MainUI::lastToggled);
    connect (ui->photoView, &PhotoView::nextImage, this, &MainUI::nextToggled);
    connect (ui->photoView, &PhotoView::prevImage, this, &MainUI::backToggled);
    connect (ui->action_Settings, &QAction::triggered, this, &MainUI::showSettings);
    connect (ui->action_Full_Screen, &QAction::toggled, this, &MainUI::fullScreenToggled);
    connect (ui->photoView, &PhotoView::zoomChanged, this, &MainUI::updateStatus);
    connect (ui->photoView, &PhotoView::clicked, this, &MainUI::toggleMoviePause);
    connect (ui->photoView, &PhotoView::dragOutRequested, this, &MainUI::startDragOut);
    connect (photoList, &PhotoList::currentChanged, this, &MainUI::showCurrent);
    connect (photoList, &PhotoList::listChanged, this, &MainUI::listChanged);
    connect (ui->action_Filmstrip, &QAction::toggled, this, &MainUI::filmstripToggled);
    connect (ui->action_Metadata, &QAction::toggled, this, &MainUI::metadataToggled);
    connect (ui->action_Rotate_Left, &QAction::triggered, this, &MainUI::rotateLeft);
    connect (ui->action_Rotate_Right, &QAction::triggered, this, &MainUI::rotateRight);
    connect (ui->action_Save_Rotation, &QAction::triggered, this, &MainUI::saveRotation);
    connect (ui->photoView, &PhotoView::rotationChanged, this, &MainUI::rotationChanged);
    connect (ui->action_Convert, &QAction::triggered, this, &MainUI::convert);
    connect (ui->action_Crop, &QAction::toggled, this, &MainUI::cropToggled);
    connect (ui->action_Refresh, &QAction::toggled, this, &MainUI::refreshToggled);
    connect (ui->action_Slideshow, &QAction::toggled, this, &MainUI::slideshowToggled);
    connect (ui->action_Latest_Image, &QAction::toggled, this, &MainUI::latestToggled);
    connect (&slideshowTimer, &QTimer::timeout, this, &MainUI::slideshowStep);
    latestTimer.setInterval (2000);
    connect (&latestTimer, &QTimer::timeout, this, &MainUI::recheckCurrent);
    connect (filmstrip, &Filmstrip::pathActivated, photoList, &PhotoList::setCurrentPath);
    connect (filmstrip, &Filmstrip::filesDropped, this, &MainUI::copyDroppedFiles);
    connect (ui->action_Lock_View, &QAction::toggled, this, &MainUI::lockViewToggled);
    connect (ui->action_Edit_Panel, &QAction::toggled, this, &MainUI::editPanelToggled);
    connect (ui->action_Directory_Tree, &QAction::toggled, this, &MainUI::directoryPanelToggled);
    connect (directoryPanel, &DirectoryPanel::directoryActivated, this, &MainUI::directoryActivated);
    connect (editPanel, &EditPanel::adjustmentsChanged, &previewTimer, qOverload<> (&QTimer::start));
    connect (&previewTimer, &QTimer::timeout, this, &MainUI::updatePreview);
    connect (editPanel, &EditPanel::saveImageRequested, this, &MainUI::saveEditedImage);
    connect (editPanel, &EditPanel::saveAdjustmentsRequested, this, &MainUI::saveAdjustments);
    connect (editPanel, &EditPanel::loadLastRequested, this, &MainUI::loadLastAdjustments);
    connect (editPanel, &EditPanel::loadFileRequested, this, &MainUI::loadAdjustmentsFile);
    connect (editPanel, &EditPanel::renameRequested, this, &MainUI::renameCurrent);
}

void MainUI::setupIcons ()
{
    ui->action_Exit->setIcon (LXDG::findIcon ("application-close", "dialog-close"));
    ui->action_Fit_to_windows->setIcon (LXDG::findIcon ("zoom-fit-best", ""));
    ui->action_Normal_Zoom->setIcon (LXDG::findIcon ("zoom-original", ""));
    ui->actionZoom_In->setIcon (LXDG::findIcon ("zoom-in", ""));
    ui->actionZoom_Out->setIcon (LXDG::findIcon ("zoom-out", ""));
    ui->actionFirst->setIcon (LXDG::findIcon ("arrow-left-double", ""));
    ui->actionBack->setIcon (LXDG::findIcon ("arrow-left", ""));
    ui->actionLast->setIcon (LXDG::findIcon ("arrow-right-double", ""));
    ui->actionNext->setIcon (LXDG::findIcon ("arrow-right", ""));
    ui->action_Settings->setIcon (LXDG::findIcon ("configure", "preferences-system"));
    ui->action_Full_Screen->setIcon (LXDG::findIcon ("view-fullscreen", ""));
    ui->action_Rotate_Left->setIcon (LXDG::findIcon ("object-rotate-left", ""));
    ui->action_Rotate_Right->setIcon (LXDG::findIcon ("object-rotate-right", ""));
    ui->action_Save_Rotation->setIcon (LXDG::findIcon ("document-save", ""));
    ui->action_Crop->setIcon (LXDG::findIcon ("transform-crop", ""));
    ui->action_Edit_Panel->setIcon (LXDG::findIcon ("document-edit", "applications-graphics"));
    ui->action_Directory_Tree->setIcon (LXDG::findIcon ("view-list-tree", "folder"));
    ui->action_Convert->setIcon (LXDG::findIcon ("document-export", "document-save-as"));
    ui->action_Filmstrip->setIcon (LXDG::findIcon ("view-list-icons", ""));
    ui->action_Metadata->setIcon (LXDG::findIcon ("document-properties", "dialog-information"));
    ui->action_Refresh->setIcon (LXDG::findIcon ("view-refresh", ""));
    ui->action_Slideshow->setIcon (LXDG::findIcon ("media-playback-start", ""));
    ui->action_Latest_Image->setIcon (LXDG::findIcon ("go-last", "document-new"));
    ui->action_Lock_View->setIcon (LXDG::findIcon ("object-locked", "lock"));
}

void MainUI::setupFilters ()
{
    foreach (const QByteArray &mimeTypeName, QImageReader::supportedMimeTypes ())
        mimeTypeFiltersReader.append (mimeTypeName);

    mimeTypeFiltersReader.sort ();

    foreach (const QByteArray &mimeTypeName, QImageWriter::supportedMimeTypes ())
        mimeTypeFiltersWriter.append (mimeTypeName);

    mimeTypeFiltersWriter.sort ();
}


// ==== PRIVATE SLOTS ====
void MainUI::fitZoomToggled ()
{
    ui->photoView->zoomFit ();
}

void MainUI::normalZoomToggled ()
{
    ui->photoView->zoomNormal ();
}

void MainUI::zoomOutToggled ()
{
    ui->photoView->zoomOut ();
}

void MainUI::zoomInToggled ()
{
    ui->photoView->zoomIn ();
}

void MainUI::firstToggled ()
{
    photoList->first ();
}

void MainUI::lastToggled ()
{
    photoList->last ();
}

void MainUI::backToggled ()
{
    photoList->previous ();
}

void MainUI::nextToggled ()
{
    photoList->next ();
}

void MainUI::closeApplication ()
{
    this->close ();
}

bool MainUI::loadFile (const QString file)
{
    stopMovie ();
    // The state of the view before the load, for the view lock.
    // The position is the value of the two scroll bars, which is exact for an image of the same size.
    // The rotation is dropped below, thus a rotated view is not kept.
    const QSize oldSize = actualImage.size ();
    const double oldZoom = ui->photoView->zoomFactor ();
    const int oldHorizontal = ui->photoView->horizontalScrollBar ()->value ();
    const int oldVertical = ui->photoView->verticalScrollBar ()->value ();
    const bool keepView = ui->action_Lock_View->isChecked () && !ui->photoView->isFitted ()
                          && ui->photoView->rotation () == 0;
    // A rotation belongs to one image and is dropped when another image is shown
    ui->photoView->setRotation (0);
    QImageReader reader (file);
    reader.setAutoTransform (true);
    const bool isAnimated = reader.supportsAnimation () && reader.imageCount () > 1;
    actualImage = reader.read (); // for an animation this is the first frame
    if (actualImage.isNull ())
    {
        // A message in the status bar does not block navigation, unlike a dialog
        pixmapItem->setPixmap (QPixmap ());
        statusBar ()->showMessage (tr ("Cannot load %1: %2").arg (QDir::toNativeSeparators (file), reader.errorString ()));
        return false;
    }
    statusBar ()->clearMessage ();
    pixmapItem->setPixmap (QPixmap::fromImage (actualImage));
    graphicsScene->setSceneRect (actualImage.rect ());

    if (keepView && !oldSize.isEmpty () && actualImage.size () == oldSize)
    {
        // View lock: the new image has the same size, thus the same area stays in the view
        ui->photoView->setZoom (oldZoom);
        ui->photoView->horizontalScrollBar ()->setValue (oldHorizontal);
        ui->photoView->verticalScrollBar ()->setValue (oldVertical);
    }
    else
    {
        ui->photoView->zoomFit ();
    }
    if (isAnimated) { startMovie (file); }
    return true;
}

void MainUI::startMovie (const QString &file)
{
    // Each frame goes into the pixmap item, so an animation zooms and pans like any image
    movie = new QMovie (file, QByteArray (), this);
    connect (movie, &QMovie::frameChanged, this, [this] () {
        pixmapItem->setPixmap (movie->currentPixmap ());
    });
    movie->start ();
}

void MainUI::stopMovie ()
{
    if (movie == nullptr) { return; }
    movie->stop ();
    movie->deleteLater ();
    movie = nullptr;
}

void MainUI::toggleMoviePause ()
{
    if (movie == nullptr) { return; }
    movie->setPaused (movie->state () == QMovie::Running);
}

void MainUI::open ()
{
    QFileDialog dialog (this, tr ("Open File"), ppath);
    dialog.setFileMode (QFileDialog::ExistingFiles);
    dialog.setAcceptMode (QFileDialog::AcceptOpen);
    dialog.setMimeTypeFilters (mimeTypeFiltersReader);
    dialog.selectMimeTypeFilter (pfilter);
    if (dialog.exec ())
    {
        const QStringList selectedFiles = dialog.selectedFiles ();
        if (selectedFiles.isEmpty ()) { return; }

        ppath = QFileInfo (selectedFiles.first ()).absolutePath (); // just the directory
        settings->setValue ("previous-path", ppath);
        pfilter = dialog.selectedMimeTypeFilter ();
        settings->setValue ("previous-filter", pfilter);
        openFiles (selectedFiles);
    }
}

bool MainUI::save ()
{
    if (actualImage.isNull ()) { return false; }
    QFileDialog dialog (this, tr ("Save as"), ppath);
    dialog.setFileMode (QFileDialog::AnyFile);
    dialog.setAcceptMode (QFileDialog::AcceptSave);
    dialog.setMimeTypeFilters (mimeTypeFiltersWriter);
    if (dialog.exec ())
    {
        QString filename = dialog.selectedFiles ().first ();
        QString error;
        // The image is saved as shown, including a rotation of the view
        if (!writeImageFile (displayedImage (), filename, -1, &error))
        {
            QMessageBox::information (this, QGuiApplication::applicationDisplayName (),
                                      tr ("Cannot write %1: %2").arg (QDir::toNativeSeparators (filename), error));
            return false;
        }
        fileWritten (filename);
    }

    return true;
}

void MainUI::print ()
{
    if (actualImage.isNull ()) { return; }
    QPrinter printer;
    QPrintDialog dialog (&printer, this);
    if (dialog.exec ())
    {
        const QImage image = displayedImage ();
        QPainter painter (&printer);
        QRect rect = painter.viewport ();
        QSize size = image.size ();
        size.scale (rect.size (), Qt::KeepAspectRatio);
        painter.setViewport (rect.x (), rect.y (), size.width (), size.height ());
        painter.setWindow (image.rect ());
        painter.drawPixmap (0, 0, QPixmap::fromImage (image));
    }
}
