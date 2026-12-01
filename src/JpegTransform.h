//===========================================
//  Lumina-Desktop source code
//  Copyright (c) 2026, jt(q5sys)
//  Available under the 3-clause BSD license
//  See the LICENSE file for full details
//===========================================
#ifndef _LUMINA_PHOTO_JPEG_TRANSFORM_H
#define _LUMINA_PHOTO_JPEG_TRANSFORM_H

#include <QByteArray>
#include <QImageIOHandler>

// Lossless rotation of jpg data and the EXIF handling that goes with it.
// This is the only file that uses libjpeg-turbo.
namespace JpegTransform
{
    // The eight ways an image can be turned and mirrored
    enum Operation { None, FlipHorizontal, FlipVertical, Transpose, Transverse, Rotate90, Rotate180, Rotate270 };

    // A jpg is displayed as: stored pixels, then the EXIF orientation, then the rotation by the user
    // (clockwise, multiple of 90). This returns the one operation that does both steps.
    Operation combine (QImageIOHandler::Transformations exifOrientation, int rotationDegrees);

    // Applies the operation without decoding the image, so no quality is lost.
    // Returns false when that is not possible: the data is not a jpg, or the image size
    // is not a multiple of its block size and an edge would have to be cut off.
    bool transformLossless (const QByteArray &source, Operation operation, QByteArray *result);

    // Sets the EXIF orientation tag to "normal" if the jpg has one. A transformed file must
    // not keep its old tag, or viewers would turn it a second time.
    void resetOrientation (QByteArray *jpeg);

    // The EXIF block of a jpg as a complete segment, empty when there is none
    QByteArray exifSegment (const QByteArray &jpeg);
    // Puts an EXIF segment into a jpg that has none (a jpg written by Qt)
    void insertExifSegment (QByteArray *jpeg, const QByteArray &segment);
}

#endif
