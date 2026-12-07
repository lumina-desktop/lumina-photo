//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2018, Loïc Bartoletti
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#ifndef _LUMINA_PHOTO_MAIN_UI_H
#define _LUMINA_PHOTO_MAIN_UI_H

#include "DirectoryPanel.h"
#include "EditPanel.h"
#include "Filmstrip.h"
#include "MetadataPanel.h"
#include "PhotoList.h"
#include "PhotoView.h"
#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QToolBar>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QLabel>
#include <QMainWindow>
#include <QMovie>
#include <QString>
#include <QStringList>
#include <QSettings>
#include <QSlider>
#include <QTimer>


namespace Ui
{
class MainUI;
};

class MainUI : public QMainWindow
{
    Q_OBJECT
    public:
    MainUI ();
    ~MainUI ();

    // Sets the size of the window from the loaded image. Call this before the window is shown.
    // Without an image the default size stays. An image that needs the full width or the
    // full height of the screen starts with a maximized window.
    void sizeToImage ();

public slots:
    void loadArguments (QStringList);

protected:
    void keyPressEvent (QKeyEvent *event) override;
    // Files and directories dropped on the window are opened
    void dragEnterEvent (QDragEnterEvent *event) override;
    void dropEvent (QDropEvent *event) override;

private:
    Ui::MainUI *ui;

    // Shortcuts of a hidden menu bar do not fire, so every action is also added to the window
    void addActionsToWindow ();

    void setupConnections ();
    void setupIcons ();
    void setupFilters();
    void setupStatusBar ();

    // One file: show it, then fill the list from its directory. Several files: exactly that list.
    void openFiles (const QStringList &paths);
    void openDirectory (const QString &directoryPath);
    bool loadFile (const QString); // simplification for loading files

    // The image as shown: the loaded image with the adjustments of the edit panel and the
    // rotation of the view applied. Save as, print, convert, and crop work on this image.
    QImage displayedImage () const;

    // Edit panel: sliders that change the colors of the image. The adjustments are applied only
    // while the panel is on. An animation cannot be adjusted.
    EditPanel *editPanel;
    QTimer previewTimer; // short delay, so a slider move does not start a calculation for each step
    bool adjustmentsActive () const;
    QString adjustmentsPath (const QString &imagePath) const; // the text file of an image
    void applyAdjustmentsText (const QString &text, const QString &sourceName);
    // Writes through a temporary file, so a failed write never damages an existing file.
    // quality: 0 to 100, or -1 for the default of the format.
    bool writeImageFile (const QImage &image, const QString &target, int quality, QString *error);
    bool writeRotated (const QString &source, const QString &target, const QByteArray &losslessJpeg, QString *error);
    // Writes an image that was made from the source file (rotated or cropped pixels).
    // For jpg to jpg the metadata of the source is carried over.
    bool writeEditedImage (const QImage &image, const QString &source, const QString &target, QString *error);
    // The three choices for saving an edited image: overwrite the original, save beside it with a
    // name suffix, or save to another name or path. Returns the chosen path, empty when cancelled.
    QString askSaveTarget (const QString &title, const QString &question, const QString &note,
                           const QString &source, const QString &nameSuffix);

    // Crop bar: mode (free form, 1:1, or a preset resolution), portrait, apply, cancel
    void setupCropBar ();
    QSize cropPresetSize () const; // empty for free form
    QToolBar *cropBar;
    QComboBox *cropModeBox;
    QCheckBox *cropPortraitBox;
    QLabel *cropSizeLabel;
    // Asks before an existing file is replaced
    bool confirmOverwrite (const QString &target);
    // Shows the result of a write and brings the list, view, and filmstrip up to date
    void fileWritten (const QString &target);

    // Animated images (gif) play through a QMovie. It is null for a still image.
    void startMovie (const QString &file);
    void stopMovie ();
    QMovie *movie = nullptr;

    QGraphicsScene *graphicsScene;
    QGraphicsPixmapItem *pixmapItem;
    QImage actualImage;

    PhotoList *photoList;

    MetadataPanel *metadataPanel;

    // Directory tree at the left edge of the window. A click on a directory opens it.
    DirectoryPanel *directoryPanel;
    void updateDirectoryPanel (); // gives the panel the directory of the current image

    // "Open with": the applications registered for the mime type of the current file
    void setupOpenWithMenu ();
    QMenu *openWithMenu;

    Filmstrip *filmstrip;
    void setupSortMenu ();
    QMenu *sortMenu;
    QActionGroup *sortKeyGroup;
    QAction *sortDescendingAction;
    QComboBox *sortBox; // the sort key choice on the toolbar

    QLabel *positionLabel;
    QLabel *sizeLabel;
    QLabel *zoomLabel;
    // Zoom slider in the status bar. The scale is logarithmic, thus each step changes
    // the zoom by the same ratio.
    QSlider *zoomSlider;
    const int zoomSliderSteps = 1000;

    QStringList mimeTypeFiltersReader;
    QStringList mimeTypeFiltersWriter;

    // Slideshow: steps through the list. Latest image mode: always shows the newest file.
    // The two are never active together.
    QTimer slideshowTimer;
    QTimer latestTimer; // reloads the current file when it changed on disk or failed to load
    void updatePolling ();

    // State of the current file when it was loaded
    QDateTime loadedModified;
    qint64 loadedSize = 0;
    bool loadFailed = false;

    // Window state to return to when full screen is left
    bool wasMaximized = false;
    QMargins normalMargins;

    QString ppath; //previous file path
    QString pfilter; //previous filter
    QSettings *settings;

private slots:
    void open ();
    bool save();
    void print();
    void closeApplication ();

    void showCurrent (const QString &path);
    void updateStatus ();
    void zoomSliderMoved (int position);

    void showSettings ();
    void applySettings (); // background color, filmstrip position, slideshow interval, wheel keys
    void fullScreenToggled (bool enabled);
    void toggleMoviePause ();
    void startDragOut (); // drag the file of the current image to another application
    void copyDroppedFiles (const QStringList &paths); // files dropped on the filmstrip are copied to the open directory
    void lockViewToggled (bool enabled);
    void rotateLeft ();
    void rotateRight ();
    void rotationChanged (int degrees);
    void saveRotation ();
    void convert ();
    void cropToggled (bool enabled);
    void cropModeChanged ();
    void updateCropSize ();
    void applyCrop ();
    void directoryPanelToggled (bool enabled);
    void directoryActivated (const QString &directoryPath);
    void editPanelToggled (bool enabled);
    void updatePreview (); // shows the image with or without the adjustments
    void saveEditedImage ();
    void saveAdjustments ();
    void loadLastAdjustments ();
    void loadAdjustmentsFile ();
    void renameCurrent (const QString &newFileName);
    void refreshToggled (bool enabled);
    void slideshowToggled (bool enabled);
    void slideshowStep ();
    void latestToggled (bool enabled);
    void showLatest ();
    void recheckCurrent ();
    void filmstripToggled (bool enabled);
    void metadataToggled (bool enabled);
    void fillOpenWithMenu ();
    void openWith (QAction *action);
    void listChanged ();
    void sortChanged ();

    // Toolbar actions
    void fitZoomToggled ();
    void normalZoomToggled ();
    void zoomOutToggled ();
    void zoomInToggled ();
    void nextToggled ();
    void backToggled ();
    void lastToggled ();
    void firstToggled ();
};

#endif
