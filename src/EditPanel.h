//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#ifndef _LUMINA_PHOTO_EDIT_PANEL_H
#define _LUMINA_PHOTO_EDIT_PANEL_H

#include "ImageAdjust.h"

#include <QCheckBox>
#include <QDockWidget>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QScrollArea>
#include <QSlider>
#include <QVariantAnimation>

// Side panel with the image adjustments: one slider for each value of Adjustments,
// buttons to save the image and to save and load the values, and a field to rename the file.
// The panel only holds the values. MainUI shows the preview and writes the files.
class EditPanel : public QDockWidget
{
    Q_OBJECT
    public:
    explicit EditPanel (QWidget *parent = nullptr);

    // Adds one button for each action (rotate, crop) at the top of the panel, two in each row
    void setToolActions (const QList<QAction *> &actions);

    Adjustments adjustments () const;
    // Sets all controls and emits adjustmentsChanged
    void setAdjustments (const Adjustments &values);

    // Call this when a different file is shown. The controls go back to the neutral values and
    // adjustmentsChanged is not emitted. canEdit false disables the controls (no image, or an animation).
    void setFile (const QString &fileName, bool canEdit);

    // Shows the panel with a move in from the right edge, or hides it with a move out.
    // animated false changes the panel immediately.
    void slide (bool visible, bool animated);

    signals:
    void adjustmentsChanged ();
    void saveImageRequested ();
    void saveAdjustmentsRequested ();
    void loadLastRequested ();
    void loadFileRequested ();
    void renameRequested (const QString &newFileName);

    private slots:
    void controlChanged ();
    void reset ();
    void renameEdited ();

    private:
    // The controls of one value. The index is the same as in adjustmentFields ().
    struct Row
    {
        QSlider *slider;
        QLabel *valueLabel;
        QCheckBox *enableBox; // the switch of the value, and the label of the row
    };
    void showValues (const Adjustments &values); // sets the controls, emits nothing
    void updateRows ();                          // value texts and the enabled state of the sliders
    void setPanelWidth (int width);              // sets the width of the panel and of its dock area

    const int sliderSteps = 200;
    const int panelWidth = 300;
    QList<Row> rows;
    QGridLayout *toolGrid;
    QScrollArea *scrollArea;
    QWidget *content;
    QLineEdit *renameEdit;
    QString shownFileName;
    QVariantAnimation slideAnimation;
};

#endif
