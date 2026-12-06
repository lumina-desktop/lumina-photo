//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#ifndef _LUMINA_PHOTO_IMAGE_ADJUST_H
#define _LUMINA_PHOTO_IMAGE_ADJUST_H

#include <QImage>
#include <QList>
#include <QString>

// The values of the edit panel. The default values do not change the image.
struct Adjustments
{
    // Each value has a switch. A value that is off does not change the image and keeps its
    // number, thus the user can compare the image with and without it.
    // These seven values start switched on, at the number that does not change the image.
    bool contrastOn = true;
    double contrast = 0.0; // -0.5 to 0.5
    bool brightnessOn = true;
    double brightness = 0.0; // -1 to 1, a gamma curve: black and white stay
    bool saturationOn = true;
    double saturation = 1.0; // 0 (gray) to 2
    bool warmthOn = true;
    double warmth = 0.0; // -1 (cooler, more blue) to 1 (warmer, more red)
    bool cyanRedOn = true;
    double cyanRed = 0.0; // -1 (cyan) to 1 (red)
    bool magentaGreenOn = true;
    double magentaGreen = 0.0; // -1 (magenta) to 1 (green)
    bool yellowBlueOn = true;
    double yellowBlue = 0.0; // -1 (yellow) to 1 (blue)

    // These corrections start switched off, at a number that has an effect
    bool lightenShadowsOn = false;
    double lightenShadows = 0.5; // 0 to 1, more light for all dark areas
    bool deepShadowsOn = false;
    double deepShadows = 0.5; // 0 to 1, more light for the darkest areas only
    bool darkenHighlightsOn = false;
    double darkenHighlights = 0.25; // 0 to 1
    bool contrastCorrectionOn = false;
    double contrastCorrection = 0.5; // 0 to 1, how much the brightness range is stretched
    bool sharpenOn = false;
    double sharpen = 0.25; // 0 to 0.5

    // True when the values do not change an image
    bool isNeutral () const;

    // The text format of the adjustments file: a comment line, then one "key=value" line per value
    QString toText () const;
    // Reads the text format. Keys that are not in the text keep their default value.
    // Returns false when the text has no known key.
    static bool fromText (const QString &text, Adjustments *result);
    // True when the text starts with the comment line that toText writes
    static bool isAdjustmentsText (const QString &text);
};

// One value of Adjustments: its key in the text format, its switch, its range,
// and the number that does not change the image
struct AdjustmentField
{
    const char *key;
    double Adjustments::*value;
    bool Adjustments::*enabled;
    double minimum;
    double maximum;
    double neutral;
};

// All values, in the sequence of the edit panel
const QList<AdjustmentField> &adjustmentFields ();

// Returns a copy of the image with the adjustments applied. The size does not change.
QImage applyAdjustments (const QImage &image, const Adjustments &adjustments);

#endif
