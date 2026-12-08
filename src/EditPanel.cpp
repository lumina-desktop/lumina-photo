//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#include "EditPanel.h"

#include <QGridLayout>
#include <QMainWindow>
#include <QPushButton>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

EditPanel::EditPanel (QWidget *parent) : QDockWidget (tr ("Edit"), parent)
{
    setObjectName ("editPanel");
    setFeatures (QDockWidget::NoDockWidgetFeatures);
    // An empty title bar has no minimum width. Thus the panel can have each width during the move.
    setTitleBarWidget (new QWidget (this));

    // The labels are in the same sequence as adjustmentFields ()
    const QStringList labels = { tr ("Contrast"), tr ("Brightness"), tr ("Saturation"), tr ("Warmth"), tr ("Cyan - Red"),
                                 tr ("Magenta - Green"), tr ("Yellow - Blue"), tr ("Lighten Shadows"),
                                 tr ("Deep Shadows"), tr ("Darken Highlights"),
                                 tr ("Contrast Correction"), tr ("Sharpen") };

    content = new QWidget (this);
    QGridLayout *grid = new QGridLayout ();
    const QList<AdjustmentField> &fields = adjustmentFields ();
    for (int i = 0; i < fields.count (); i++)
    {
        Row row;
        // The check box is the label of the row and the switch of the value
        row.enableBox = new QCheckBox (labels.at (i), content);
        row.enableBox->setFocusPolicy (Qt::NoFocus);
        grid->addWidget (row.enableBox, i, 0);
        connect (row.enableBox, &QCheckBox::toggled, this, &EditPanel::controlChanged);
        row.slider = new QSlider (Qt::Horizontal, content);
        row.slider->setRange (0, sliderSteps);
        row.slider->setPageStep (sliderSteps / 10);
        // The sliders must not take the keyboard focus, because the arrow keys change the image
        row.slider->setFocusPolicy (Qt::NoFocus);
        row.valueLabel = new QLabel (content);
        row.valueLabel->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
        row.valueLabel->setMinimumWidth (row.valueLabel->fontMetrics ().horizontalAdvance ("-0.00"));
        grid->addWidget (row.slider, i, 1);
        grid->addWidget (row.valueLabel, i, 2);
        connect (row.slider, &QSlider::valueChanged, this, &EditPanel::controlChanged);
        rows << row;
    }
    grid->setColumnStretch (1, 1);

    QPushButton *resetButton = new QPushButton (tr ("Reset"), content);
    QPushButton *saveImageButton = new QPushButton (tr ("Save Image..."), content);
    QPushButton *saveValuesButton = new QPushButton (tr ("Save Adjustments"), content);
    QPushButton *loadLastButton = new QPushButton (tr ("Load Last"), content);
    QPushButton *loadFileButton = new QPushButton (tr ("Load from File..."), content);
    resetButton->setToolTip (tr ("Set all values back, so the image is not changed"));
    saveImageButton->setToolTip (tr ("Save the image with the adjustments"));
    saveValuesButton->setToolTip (tr ("Save the values to a text file with the name of the image"));
    loadLastButton->setToolTip (tr ("Apply the values that were saved most recently"));
    loadFileButton->setToolTip (tr ("Apply the values of an adjustments file"));
    renameEdit = new QLineEdit (content);
    renameEdit->setToolTip (tr ("Type a new file name and press Enter to rename the image file"));

    QGridLayout *buttons = new QGridLayout ();
    buttons->addWidget (resetButton, 0, 0);
    buttons->addWidget (saveImageButton, 0, 1);
    buttons->addWidget (saveValuesButton, 1, 0, 1, 2);
    buttons->addWidget (loadLastButton, 2, 0);
    buttons->addWidget (loadFileButton, 2, 1);

    // The buttons for rotation and crop. MainUI gives them their actions (setToolActions).
    toolGrid = new QGridLayout ();

    QVBoxLayout *layout = new QVBoxLayout (content);
    layout->addLayout (toolGrid);
    layout->addSpacing (8);
    layout->addLayout (grid);
    layout->addSpacing (8);
    layout->addLayout (buttons);
    layout->addSpacing (8);
    layout->addWidget (new QLabel (tr ("Rename:"), content));
    layout->addWidget (renameEdit);
    layout->addStretch ();

    // The scroll area shows a part of the content during the move, and gives a vertical
    // scroll bar when the window is too short for all controls
    scrollArea = new QScrollArea (this);
    scrollArea->setFrameShape (QFrame::NoFrame);
    scrollArea->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
    scrollArea->setWidgetResizable (true);
    content->setMinimumWidth (panelWidth - style ()->pixelMetric (QStyle::PM_ScrollBarExtent));
    scrollArea->setWidget (content);
    scrollArea->setFixedWidth (0);
    setWidget (scrollArea);

    slideAnimation.setDuration (200);
    slideAnimation.setEasingCurve (QEasingCurve::OutCubic);
    connect (&slideAnimation, &QVariantAnimation::valueChanged, this, [this] (const QVariant &value) {
        setPanelWidth (value.toInt ());
    });
    connect (&slideAnimation, &QVariantAnimation::finished, this, [this] () {
        if (scrollArea->width () == 0) { hide (); }
    });

    connect (resetButton, &QPushButton::clicked, this, &EditPanel::reset);
    connect (saveImageButton, &QPushButton::clicked, this, &EditPanel::saveImageRequested);
    connect (saveValuesButton, &QPushButton::clicked, this, &EditPanel::saveAdjustmentsRequested);
    connect (loadLastButton, &QPushButton::clicked, this, &EditPanel::loadLastRequested);
    connect (loadFileButton, &QPushButton::clicked, this, &EditPanel::loadFileRequested);
    connect (renameEdit, &QLineEdit::returnPressed, this, &EditPanel::renameEdited);

    showValues (Adjustments ());
    content->setEnabled (false);
}

void EditPanel::setToolActions (const QList<QAction *> &actions)
{
    for (int i = 0; i < actions.count (); i++)
    {
        // A button with an action shows the icon, the text, and the state of the action.
        // The same action is in the menu, thus the two always agree.
        QToolButton *button = new QToolButton (content);
        button->setDefaultAction (actions.at (i));
        button->setToolButtonStyle (Qt::ToolButtonTextBesideIcon);
        button->setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Fixed);
        button->setFocusPolicy (Qt::NoFocus);
        toolGrid->addWidget (button, i / 2, i % 2);
    }
}

Adjustments EditPanel::adjustments () const
{
    Adjustments values;
    const QList<AdjustmentField> &fields = adjustmentFields ();
    for (int i = 0; i < fields.count (); i++)
    {
        const AdjustmentField &field = fields.at (i);
        const double part = double (rows.at (i).slider->value ()) / sliderSteps;
        values.*field.value = field.minimum + part * (field.maximum - field.minimum);
        values.*field.enabled = rows.at (i).enableBox->isChecked ();
    }
    return values;
}

void EditPanel::showValues (const Adjustments &values)
{
    const QList<AdjustmentField> &fields = adjustmentFields ();
    for (int i = 0; i < fields.count (); i++)
    {
        const AdjustmentField &field = fields.at (i);
        const double part = (values.*field.value - field.minimum) / (field.maximum - field.minimum);
        // The signals are blocked, because one change of all values must give one preview
        rows.at (i).slider->blockSignals (true);
        rows.at (i).slider->setValue (qRound (part * sliderSteps));
        rows.at (i).slider->blockSignals (false);
        rows.at (i).enableBox->blockSignals (true);
        rows.at (i).enableBox->setChecked (values.*field.enabled);
        rows.at (i).enableBox->blockSignals (false);
    }
    updateRows ();
}

void EditPanel::updateRows ()
{
    const Adjustments values = adjustments ();
    const QList<AdjustmentField> &fields = adjustmentFields ();
    for (int i = 0; i < fields.count (); i++)
    {
        const AdjustmentField &field = fields.at (i);
        rows.at (i).valueLabel->setText (QString::number (values.*field.value, 'f', 2));
        const bool isUsed = values.*field.enabled;
        rows.at (i).slider->setEnabled (isUsed);
        rows.at (i).valueLabel->setEnabled (isUsed);
    }
}

void EditPanel::setAdjustments (const Adjustments &values)
{
    showValues (values);
    emit adjustmentsChanged ();
}

void EditPanel::setFile (const QString &fileName, bool canEdit)
{
    shownFileName = fileName;
    renameEdit->setText (fileName);
    showValues (Adjustments ());
    content->setEnabled (canEdit);
}

void EditPanel::slide (bool visible, bool animated)
{
    slideAnimation.stop ();
    if (!animated)
    {
        // The main window accepts a width only while the panel is shown. Thus the panel is
        // shown before it gets its width, and it gets the width 0 before it is hidden.
        if (visible) { show (); }
        setPanelWidth (visible ? panelWidth : 0);
        if (!visible) { hide (); }
        return;
    }
    // A move that was stopped continues from the width that the panel has now
    const int startWidth = isHidden () ? 0 : scrollArea->width ();
    if (visible) { show (); }
    slideAnimation.setStartValue (startWidth);
    slideAnimation.setEndValue (visible ? panelWidth : 0);
    slideAnimation.start ();
}

void EditPanel::setPanelWidth (int width)
{
    scrollArea->setFixedWidth (width);
    // The main window keeps a size for each dock widget. That size is 0 from the time the panel
    // was shown. If it stays 0, the main window gives the space of this panel to the metadata
    // panel. Thus the main window must get the new width too.
    QMainWindow *window = qobject_cast<QMainWindow *> (parentWidget ());
    if (window != nullptr && !isHidden ()) { window->resizeDocks ({ this }, { width }, Qt::Horizontal); }
}

void EditPanel::controlChanged ()
{
    updateRows ();
    emit adjustmentsChanged ();
}

void EditPanel::reset ()
{
    setAdjustments (Adjustments ());
}

void EditPanel::renameEdited ()
{
    const QString newFileName = renameEdit->text ().trimmed ();
    // The focus goes back to the window, so the arrow keys change the image again
    renameEdit->clearFocus ();
    if (newFileName.isEmpty () || newFileName == shownFileName)
    {
        renameEdit->setText (shownFileName);
        return;
    }
    emit renameRequested (newFileName);
    // When the rename was done, setFile has set the new name. If not, the old name comes back.
    renameEdit->setText (shownFileName);
}
