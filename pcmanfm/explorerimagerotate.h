// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Girar para a esquerda / direita" of the command bar (wave 37): turns image FILES a quarter turn, without ever putting the user's photo at risk.
// No widgets: QtCore + QtGui (QImage) + POSIX, so it is tested against real files in a private folder.
//   * JPEG is NOT recompressed: the pixels stay byte for byte, the EXIF Orientation tag says how to show them (what a lossless rotate does for a
//     file without the tool: the system has no jpegtran/exiftran and nothing is installed). The tag is edited in a COPY of the file's bytes; a file without
//     the tag (or without EXIF at all) gets it added (a minimal APP1 segment), nothing else of the file changes.
//   * PNG / BMP (and WebP / TIFF when this Qt can write them): the pixels are turned by Qt (exact, no interpolation), the format, depth, alpha channel,
//     text chunks, colour profile and resolution are kept. GIF (animated or not), animated PNG/WebP, multi-page TIFF, SVG, HEIC...: not touched.
//   * the write is atomic: a hidden temporary file in the SAME folder (same permissions / owner / extended attributes), read back and checked (the rotated size)
//     BEFORE it replaces the original with rename(2). Any failure leaves the original intact. Symbolic links and read-only files are refused.
#ifndef EXPLORERIMAGEROTATE_H
#define EXPLORERIMAGEROTATE_H

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <functional>

namespace PCManFM {
namespace ExplorerImageRotate {

enum class Direction { Left, Right };

enum class Kind { Unsupported, Jpeg, Png, Bmp, Webp, Tiff };

// What a mime type is, for the button (NO file access: the bar asks on every selection change). Only the types this Qt can also write.
Kind kindOfMime(const QByteArray& mime);
// What the bytes are (magic numbers, not the extension).
Kind kindOfData(const QByteArray& head);
// The bar's yes/no for a selection of mime types: at least one can be rotated.
bool anySupported(const QList<QByteArray>& mimes);

// EXIF Orientation after turning the DISPLAYED picture a quarter turn: 1 -> 8 (left) / 6 (right) ... for the eight values; 0 for anything else.
int rotatedOrientation(int orientation, Direction direction);

// The JPEG bytes with the Orientation of the picture turned (all the rest, the entropy-coded data included, untouched). false + error: nothing usable.
bool jpegRotateOrientation(const QByteArray& jpeg, Direction direction, QByteArray* out, QString* error);
// Orientation of a JPEG (1..8), 0 = no tag, -1 = malformed EXIF.
int jpegOrientation(const QByteArray& jpeg);

struct Outcome {
    bool ok = false;
    QString message;            // translated reason when !ok (one sentence, no path)
};
// Rotates ONE file (blocking: call it from a worker thread). `path` is the absolute path of a local file.
Outcome rotateFile(const QString& path, Direction direction);

// Test seams (never set in production).
void setWriteLimitForTesting(qint64 bytes);               // >= 0: the write of the temporary file fails (ENOSPC) after that many bytes; -1 = off
void setBeforeReplaceHookForTesting(std::function<void(const QString& temporary)> hook);   // runs right before rename(2)
QStringList temporariesIn(const QString& folder);          // leftovers of a failed run (hidden, ".<name>.rotate-XXXXXX"): the tests assert there are none

}  // namespace ExplorerImageRotate
}  // namespace PCManFM

#endif
