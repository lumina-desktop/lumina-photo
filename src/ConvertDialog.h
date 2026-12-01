//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#ifndef _LUMINA_PHOTO_CONVERT_DIALOG_H
#define _LUMINA_PHOTO_CONVERT_DIALOG_H

#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QSlider>

// Asks for the target format, the quality, and the output file of a conversion
class ConvertDialog : public QDialog
{
    Q_OBJECT
    public:
    ConvertDialog (const QString &sourcePath, QWidget *parent = nullptr);

    QString targetPath () const;
    int quality () const; // 0 to 100, or -1 when the format has no quality setting

    private slots:
    void formatChanged ();
    void browse ();

    private:
    QString sourcePath;
    QComboBox *formatBox;
    QSlider *qualitySlider;
    QLabel *qualityLabel;
    QLineEdit *pathEdit;
};

#endif
