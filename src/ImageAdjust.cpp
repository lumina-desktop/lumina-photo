//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#include "ImageAdjust.h"

#include <QStringList>
#include <QtMath>
#include <cmath>

static const char *headerLine = "# lumina-photo adjustments";
static const char *enabledSuffix = "-enabled";

const QList<AdjustmentField> &adjustmentFields ()
{
    static const QList<AdjustmentField> fields = {
        { "contrast", &Adjustments::contrast, &Adjustments::contrastOn, -0.5, 0.5, 0.0 },
        { "brightness", &Adjustments::brightness, &Adjustments::brightnessOn, -1.0, 1.0, 0.0 },
        { "saturation", &Adjustments::saturation, &Adjustments::saturationOn, 0.0, 2.0, 1.0 },
        { "warmth", &Adjustments::warmth, &Adjustments::warmthOn, -1.0, 1.0, 0.0 },
        { "cyan-red",&Adjustments::cyanRed, &Adjustments::cyanRedOn, -1.0, 1.0, 0.0 },
        { "magenta-green", &Adjustments::magentaGreen, &Adjustments::magentaGreenOn, -1.0, 1.0, 0.0 },
        { "yellow-blue", &Adjustments::yellowBlue, &Adjustments::yellowBlueOn, -1.0, 1.0, 0.0 },
        { "lighten-shadows", &Adjustments::lightenShadows, &Adjustments::lightenShadowsOn, 0.0, 1.0, 0.0 },
        { "deep-shadows", &Adjustments::deepShadows, &Adjustments::deepShadowsOn, 0.0, 1.0, 0.0 },
        { "darken-highlights", &Adjustments::darkenHighlights, &Adjustments::darkenHighlightsOn, 0.0, 1.0, 0.0 },
        { "contrast-correction", &Adjustments::contrastCorrection, &Adjustments::contrastCorrectionOn, 0.0, 1.0, 0.0 },
        { "sharpen", &Adjustments::sharpen, &Adjustments::sharpenOn, 0.0, 0.5, 0.0 }
    };
    return fields;
}

bool Adjustments::isNeutral () const
{
    // A value does not change the image when it is off or when it has its neutral number
    for (const AdjustmentField &field : adjustmentFields ())
    {
        if (this->*field.enabled && this->*field.value != field.neutral) { return false; }
    }
    return true;
}

QString Adjustments::toText () const
{
    QString text = QString (headerLine) + "\n";
    for (const AdjustmentField &field : adjustmentFields ())
    {
        text += QString ("%1=%2\n").arg (field.key, QString::number (this->*field.value, 'f', 2));
        text += QString ("%1%2=%3\n").arg (field.key, enabledSuffix).arg (this->*field.enabled ? 1 : 0);
    }
    return text;
}

bool Adjustments::fromText (const QString &text, Adjustments *result)
{
    Adjustments values;
    bool keyFound = false;
    const QStringList lines = text.split ('\n');
    for (const QString &line : lines)
    {
        const int separator = line.indexOf ('=');
        if (line.startsWith ('#') || separator < 0) { continue; }
        const QString key = line.left (separator).trimmed ();
        bool isNumber = false;
        const double number = line.mid (separator + 1).trimmed ().toDouble (&isNumber);
        if (!isNumber) { continue; }

        for (const AdjustmentField &field : adjustmentFields ())
        {
            if (key == field.key)
            {
                values.*field.value = qBound (field.minimum, number, field.maximum);
                keyFound = true;
            }
            else if (key == QString (field.key) + enabledSuffix)
            {
                values.*field.enabled = (number != 0.0);
                keyFound = true;
            }
        }
    }
    if (keyFound) { *result = values; }
    return keyFound;
}

bool Adjustments::isAdjustmentsText (const QString &text)
{
    return text.startsWith (headerLine);
}

// ==== PIXEL OPERATIONS ====
static int clampByte (int value)
{
    return qBound (0, value, 255);
}

// Brightness of a color, 0 to 255
static int lumaOf (QRgb pixel)
{
    return (qRed (pixel) * 77 + qGreen (pixel) * 150 + qBlue (pixel) * 29) >> 8;
}

// Facts about the full image, for the automatic contrast correction
struct ImageStatistics
{
    double darkLevel = 0.0;    // 0 to 1. Only 0.5% of the pixels are darker.
    double brightLevel = 1.0;  // 0 to 1. Only 0.5% of the pixels are brighter.
};

static ImageStatistics measureImage (const QImage &image)
{
    // A grid of about 500 x 500 pixels is sufficient and keeps the time short for large images
    const int step = qMax (1, qMax (image.width (), image.height ()) / 500);
    qint64 histogram[256] = { 0 };
    qint64 count = 0;
    for (int y = 0; y < image.height (); y += step)
    {
        const QRgb *line = reinterpret_cast<const QRgb *> (image.constScanLine (y));
        for (int x = 0; x < image.width (); x += step)
        {
            histogram[lumaOf (line[x])]++;
            count++;
        }
    }

    ImageStatistics statistics;
    if (count == 0) { return statistics; }
    const qint64 cutoff = count / 200;
    int dark = 0;
    int bright = 255;
    for (qint64 below = histogram[0]; below <= cutoff && dark < 254; below += histogram[dark]) { dark++; }
    for (qint64 above = histogram[255]; above <= cutoff && bright > dark + 1; above += histogram[bright]) { bright--; }
    statistics.darkLevel = dark / 255.0;
    statistics.brightLevel = bright / 255.0;
    return statistics;
}

// Makes the three tables (red, green, blue) for all operations that change a pixel
// without a look at other pixels: contrast correction, warmth, color balance, contrast, brightness.
static void makeChannelTables (const Adjustments &adjustments, const ImageStatistics &statistics, uchar tables[3][256])
{
    const double balance[3] = { adjustments.cyanRed, adjustments.magentaGreen, adjustments.yellowBlue };
    const double stretch = adjustments.contrastCorrectionOn ? adjustments.contrastCorrection : 0.0;
    // A warmer image (lower color temperature) has more red and less blue. A cooler image has the opposite.
    const double warmthGain[3] = { 1.0 + 0.3 * adjustments.warmth, 1.0, 1.0 - 0.3 * adjustments.warmth };
    const double levelRange = statistics.brightLevel - statistics.darkLevel;
    // Contrast -0.5 gives half of the slope, contrast 0.5 gives two times the slope
    const double slope = std::pow (4.0, adjustments.contrast);
    // Brightness 1 gives the exponent 0.5 (brighter), brightness -1 gives the exponent 2 (darker)
    const double exponent = std::pow (2.0, -adjustments.brightness);

    for (int channel = 0; channel < 3; channel++)
    {
        const double gain = warmthGain[channel] * (1.0 + 0.4 * balance[channel]);
        for (int level = 0; level < 256; level++)
        {
            double value = level / 255.0;
            if (stretch > 0.0 && levelRange > 0.0)
            {
                const double stretched = (value - statistics.darkLevel) / levelRange;
                value += stretch * (stretched - value);
            }
            value *= gain;
            value = (value - 0.5) * slope + 0.5;
            value = std::pow (qBound (0.0, value, 1.0), exponent);
            tables[channel][level] = uchar (qRound (value * 255.0));
        }
    }
}

// The brightness of the area around each pixel, as an image of the same size.
// The image is made very small and then large again, which gives a soft copy at a low cost.
static QImage localBrightness (const QImage &image)
{
    const QImage gray = image.convertToFormat (QImage::Format_Grayscale8);
    const QSize smallSize = image.size ().scaled (96, 96, Qt::KeepAspectRatio).expandedTo (QSize (1, 1));
    const QImage small = gray.scaled (smallSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return small.scaled (image.size (), Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat (QImage::Format_Grayscale8);
}

// Makes the table of the gain for each local brightness. The gain 256 does not change a pixel.
static void makeGainTable (const Adjustments &adjustments, int table[256])
{
    const double lighten = adjustments.lightenShadowsOn ? adjustments.lightenShadows : 0.0;
    const double darken = adjustments.darkenHighlightsOn ? adjustments.darkenHighlights : 0.0;
    const double deep = adjustments.deepShadowsOn ? adjustments.deepShadows : 0.0;
    for (int level = 0; level < 256; level++)
    {
        const double brightness = level / 255.0;
        // "Lighten shadows" gives more light to all dark areas. "Deep shadows" has a steeper
        // curve: it gives much light to the darkest areas and almost none to the other areas.
        const double shadowGain = 1.0 + lighten * std::pow (1.0 - brightness, 2.0) + 3.0 * deep * std::pow (1.0 - brightness, 4.0);
        const double highlightGain = 1.0 - 0.6 * darken * std::pow (brightness, 3.0);
        table[level] = qRound (256.0 * shadowGain * highlightGain);
    }
}

// Each pixel moves away from the average of its four neighbors
static void sharpenImage (QImage *image, double amount)
{
    const int strength = qRound (amount * 2.0 * 256.0);
    if (strength == 0 || image->width () < 3 || image->height () < 3) { return; }
    const QImage source = image->copy ();
    for (int y = 1; y < image->height () - 1; y++)
    {
        const QRgb *above = reinterpret_cast<const QRgb *> (source.constScanLine (y - 1));
        const QRgb *middle = reinterpret_cast<const QRgb *> (source.constScanLine (y));
        const QRgb *below = reinterpret_cast<const QRgb *> (source.constScanLine (y + 1));
        QRgb *target = reinterpret_cast<QRgb *> (image->scanLine (y));
        for (int x = 1; x < image->width () - 1; x++)
        {
            const QRgb pixel = middle[x];
            const int redNear = (qRed (above[x]) + qRed (below[x]) + qRed (middle[x - 1]) + qRed (middle[x + 1])) / 4;
            const int greenNear = (qGreen (above[x]) + qGreen (below[x]) + qGreen (middle[x - 1]) + qGreen (middle[x + 1])) / 4;
            const int blueNear = (qBlue (above[x]) + qBlue (below[x]) + qBlue (middle[x - 1]) + qBlue (middle[x + 1])) / 4;
            const int red = qRed (pixel) + (((qRed (pixel) - redNear) * strength) >> 8);
            const int green = qGreen (pixel) + (((qGreen (pixel) - greenNear) * strength) >> 8);
            const int blue = qBlue (pixel) + (((qBlue (pixel) - blueNear) * strength) >> 8);
            target[x] = qRgba (clampByte (red), clampByte (green), clampByte (blue), qAlpha (pixel));
        }
    }
}

QImage applyAdjustments (const QImage &image, const Adjustments &panelValues)
{
    if (image.isNull () || panelValues.isNeutral ()) { return image; }
    // A value that is off gets its neutral number. Thus the operations below do not
    // have to examine the switches.
    Adjustments adjustments = panelValues;
    for (const AdjustmentField &field : adjustmentFields ())
    {
        if (!(adjustments.*field.enabled)) { adjustments.*field.value = field.neutral; }
    }
    // The color values must not be multiplied by the transparency, or the tables give wrong colors
    QImage result = image.convertToFormat (image.hasAlphaChannel () ? QImage::Format_ARGB32 : QImage::Format_RGB32);

    ImageStatistics statistics;
    if (adjustments.contrastCorrectionOn) { statistics = measureImage (result); }
    uchar tables[3][256];
    makeChannelTables (adjustments, statistics, tables);

    const bool useLocalGain = (adjustments.lightenShadowsOn && adjustments.lightenShadows > 0.0)
                              || (adjustments.deepShadowsOn && adjustments.deepShadows > 0.0)
                              || (adjustments.darkenHighlightsOn && adjustments.darkenHighlights > 0.0);
    QImage nearBrightness;
    int gainTable[256];
    if (useLocalGain)
    {
        nearBrightness = localBrightness (result);
        makeGainTable (adjustments, gainTable);
    }
    const int saturation = qRound (adjustments.saturation * 256.0);

    for (int y = 0; y < result.height (); y++)
    {
        QRgb *line = reinterpret_cast<QRgb *> (result.scanLine (y));
        const uchar *nearLine = useLocalGain ? nearBrightness.constScanLine (y) : nullptr;
        for (int x = 0; x < result.width (); x++)
        {
            const QRgb pixel = line[x];
            int red = tables[0][qRed (pixel)];
            int green = tables[1][qGreen (pixel)];
            int blue = tables[2][qBlue (pixel)];
            if (useLocalGain)
            {
                const int gain = gainTable[nearLine[x]];
                red = (red * gain) >> 8;
                green = (green * gain) >> 8;
                blue = (blue * gain) >> 8;
            }
            if (saturation != 256)
            {
                // Each channel moves away from the gray of the pixel, or to it
                const int gray = (red * 77 + green * 150 + blue * 29) >> 8;
                red = gray + (((red - gray) * saturation) >> 8);
                green = gray + (((green - gray) * saturation) >> 8);
                blue = gray + (((blue - gray) * saturation) >> 8);
            }
            line[x] = qRgba (clampByte (red), clampByte (green), clampByte (blue), qAlpha (pixel));
        }
    }

    if (adjustments.sharpenOn) { sharpenImage (&result, adjustments.sharpen); }
    return result;
}
