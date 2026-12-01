//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#ifndef _LUMINA_PHOTO_METADATA_PANEL_H
#define _LUMINA_PHOTO_METADATA_PANEL_H

#include <QDockWidget>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QSize>
#include <QTimer>
#include <QTreeWidget>

// Side panel with facts about the current file and its metadata.
// The metadata comes from the external exiftool program, as in qexif. Without exiftool
// the panel shows the file facts and a notice.
class MetadataPanel : public QDockWidget
{
    Q_OBJECT
    public:
    explicit MetadataPanel (QWidget *parent = nullptr);

    // readTags false: show the file facts only and do not start exiftool
    void setFile (const QString &path, const QSize &imageSize, bool readTags);

    // Turns the text output of "exiftool -a -G1 -s" into rows of group, tag, value
    static QList<QStringList> parseExiftoolOutput (const QString &output);

    protected:
    void showEvent (QShowEvent *event) override;

    private slots:
    void load ();
    void applyFilter ();
    void copySelection ();

    private:
    void addRow (const QString &group, const QString &tag, const QString &value);
    void stopProcess ();

    QString filePath;
    QSize pixelSize;
    bool tagsWanted = true;
    bool isLoaded = false;   // the panel shows the data of filePath
    QTimer loadTimer;        // short delay, so stepping quickly through images starts no work
    QProcess *process = nullptr;

    QLineEdit *filterEdit;
    QTreeWidget *tree;
    QLabel *noticeLabel;
};

#endif
