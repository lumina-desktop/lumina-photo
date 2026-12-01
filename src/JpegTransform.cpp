//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#include "JpegTransform.h"

#include <QTransform>
#include <cstring>
#include <turbojpeg.h>

namespace
{
    // Each operation as a matrix, in image coordinates (x to the right, y down)
    QTransform matrixOf (JpegTransform::Operation operation)
    {
        switch (operation)
        {
            case JpegTransform::FlipHorizontal: return QTransform (-1, 0, 0, 1, 0, 0);
            case JpegTransform::FlipVertical: return QTransform (1, 0, 0, -1, 0, 0);
            case JpegTransform::Transpose: return QTransform (0, 1, 1, 0, 0, 0);
            case JpegTransform::Transverse: return QTransform (0, -1, -1, 0, 0, 0);
            case JpegTransform::Rotate90: return QTransform (0, 1, -1, 0, 0, 0);
            case JpegTransform::Rotate180: return QTransform (-1, 0, 0, -1, 0, 0);
            case JpegTransform::Rotate270: return QTransform (0, -1, 1, 0, 0, 0);
            default: return QTransform ();
        }
    }

    JpegTransform::Operation operationOfExif (QImageIOHandler::Transformations orientation)
    {
        // Qt names: Mirror is a horizontal mirror, Flip is a vertical flip, Rotate90 is clockwise
        switch (orientation)
        {
            case QImageIOHandler::TransformationMirror: return JpegTransform::FlipHorizontal;
            case QImageIOHandler::TransformationFlip: return JpegTransform::FlipVertical;
            case QImageIOHandler::TransformationRotate180: return JpegTransform::Rotate180;
            case QImageIOHandler::TransformationRotate90: return JpegTransform::Rotate90;
            case QImageIOHandler::TransformationMirrorAndRotate90: return JpegTransform::Transverse;
            case QImageIOHandler::TransformationFlipAndRotate90: return JpegTransform::Transpose;
            case QImageIOHandler::TransformationRotate270: return JpegTransform::Rotate270;
            default: return JpegTransform::None;
        }
    }

    int turboOperation (JpegTransform::Operation operation)
    {
        switch (operation)
        {
            case JpegTransform::FlipHorizontal: return TJXOP_HFLIP;
            case JpegTransform::FlipVertical: return TJXOP_VFLIP;
            case JpegTransform::Transpose: return TJXOP_TRANSPOSE;
            case JpegTransform::Transverse: return TJXOP_TRANSVERSE;
            case JpegTransform::Rotate90: return TJXOP_ROT90;
            case JpegTransform::Rotate180: return TJXOP_ROT180;
            case JpegTransform::Rotate270: return TJXOP_ROT270;
            default: return TJXOP_NONE;
        }
    }

    int readNumber (const QByteArray &data, int position, int byteCount, bool bigEndian)
    {
        int number = 0;
        for (int i = 0; i < byteCount; i++)
        {
            const int byte = static_cast<unsigned char> (data.at (position + (bigEndian ? i : byteCount - 1 - i)));
            number = (number << 8) | byte;
        }
        return number;
    }

    // Finds the EXIF segment (marker FF E1 with the "Exif" header). Returns its start, or -1.
    // length receives the size of the whole segment including the two marker bytes.
    int findExifSegment (const QByteArray &jpeg, int *length)
    {
        if (jpeg.size () < 4 || static_cast<unsigned char> (jpeg.at (0)) != 0xFF || static_cast<unsigned char> (jpeg.at (1)) != 0xD8)
        {
            return -1;
        }
        int position = 2;
        while (position + 4 <= jpeg.size ())
        {
            if (static_cast<unsigned char> (jpeg.at (position)) != 0xFF) { return -1; }
            const int marker = static_cast<unsigned char> (jpeg.at (position + 1));
            if (marker == 0xDA || marker == 0xD9) { return -1; } // image data starts, no EXIF before it
            const int segmentLength = readNumber (jpeg, position + 2, 2, true);
            if (segmentLength < 2 || position + 2 + segmentLength > jpeg.size ()) { return -1; }
            if (marker == 0xE1 && segmentLength >= 8 && jpeg.mid (position + 4, 6) == QByteArray ("Exif\0\0", 6))
            {
                *length = segmentLength + 2;
                return position;
            }
            position += 2 + segmentLength;
        }
        return -1;
    }
}

JpegTransform::Operation JpegTransform::combine (QImageIOHandler::Transformations exifOrientation, int rotationDegrees)
{
    const int quarterTurns = (((rotationDegrees / 90) % 4) + 4) % 4;
    const Operation rotations[4] = { None, Rotate90, Rotate180, Rotate270 };
    // The EXIF step is applied first, then the rotation
    const QTransform total = matrixOf (operationOfExif (exifOrientation)) * matrixOf (rotations[quarterTurns]);

    const Operation operations[8] = { None, FlipHorizontal, FlipVertical, Transpose, Transverse, Rotate90, Rotate180, Rotate270 };
    for (Operation operation : operations)
    {
        if (matrixOf (operation) == total) { return operation; }
    }
    return None;
}

bool JpegTransform::transformLossless (const QByteArray &source, Operation operation, QByteArray *result)
{
    tjhandle handle = tjInitTransform ();
    if (handle == nullptr) { return false; }

    tjtransform transform;
    std::memset (&transform, 0, sizeof (transform));
    transform.op = turboOperation (operation);
    // PERFECT: fail when an edge would have to be cut off, in place of cutting it
    transform.options = TJXOPT_PERFECT;
#ifdef TJXOPT_OPTIMIZE
    // Optimized compression tables keep the file size close to the original (libjpeg-turbo 3.0 and newer)
    transform.options |= TJXOPT_OPTIMIZE;
#endif

    unsigned char *output = nullptr;
    unsigned long outputSize = 0;
    const int status = tjTransform (handle, reinterpret_cast<const unsigned char *> (source.constData ()),
                                    static_cast<unsigned long> (source.size ()), 1, &output, &outputSize, &transform, 0);
    const bool worked = (status == 0 && output != nullptr);
    if (worked)
    {
        *result = QByteArray (reinterpret_cast<const char *> (output), static_cast<qsizetype> (outputSize));
    }
    if (output != nullptr) { tjFree (output); }
    tjDestroy (handle);
    return worked;
}

void JpegTransform::resetOrientation (QByteArray *jpeg)
{
    int segmentLength = 0;
    const int segmentStart = findExifSegment (*jpeg, &segmentLength);
    if (segmentStart < 0) { return; }

    // After the marker (2), the length (2) and "Exif\0\0" (6) comes a TIFF block
    const int tiffStart = segmentStart + 10;
    const int segmentEnd = segmentStart + segmentLength;
    if (tiffStart + 8 > segmentEnd) { return; }
    const QByteArray byteOrder = jpeg->mid (tiffStart, 2);
    if (byteOrder != "II" && byteOrder != "MM") { return; }
    const bool bigEndian = (byteOrder == "MM");

    const int directoryStart = tiffStart + readNumber (*jpeg, tiffStart + 4, 4, bigEndian);
    if (directoryStart < tiffStart || directoryStart + 2 > segmentEnd) { return; }
    const int entryCount = readNumber (*jpeg, directoryStart, 2, bigEndian);
    for (int entry = 0; entry < entryCount; entry++)
    {
        // Each entry: tag (2), type (2), count (4), value (4)
        const int entryStart = directoryStart + 2 + entry * 12;
        if (entryStart + 12 > segmentEnd) { return; }
        if (readNumber (*jpeg, entryStart, 2, bigEndian) == 0x0112)
        {
            // Orientation is one 16 bit number stored in the value field. 1 means normal.
            (*jpeg)[entryStart + 8] = bigEndian ? 0 : 1;
            (*jpeg)[entryStart + 9] = bigEndian ? 1 : 0;
            return;
        }
    }
}

QByteArray JpegTransform::exifSegment (const QByteArray &jpeg)
{
    int segmentLength = 0;
    const int segmentStart = findExifSegment (jpeg, &segmentLength);
    if (segmentStart < 0) { return QByteArray (); }
    return jpeg.mid (segmentStart, segmentLength);
}

void JpegTransform::insertExifSegment (QByteArray *jpeg, const QByteArray &segment)
{
    if (segment.isEmpty () || jpeg->size () < 2) { return; }
    int existingLength = 0;
    if (findExifSegment (*jpeg, &existingLength) >= 0) { return; }
    // Directly after the two start bytes of the file
    jpeg->insert (2, segment);
}
