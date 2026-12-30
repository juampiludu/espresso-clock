// SPDX-License-Identifier: MIT
#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>

// A small QR code encoder (ISO/IEC 18004), just what the photo screen needs:
// a short address, as bytes, with error correction level M (a phone still
// reads it with about 15 % of it damaged or covered by a reflection).
//
// Only versions 1 to 3 (21 to 29 modules a side, up to 42 bytes): there the
// data is a single block and there is at most one alignment pattern, which
// leaves out most of what a general encoder has to do.
namespace QrCode {

inline constexpr int kMaxBytes = 42;

// The code as an image of one pixel per module, black on white and without
// margin. Null when the text is empty or too long.
QImage encode(const QByteArray &text);

// The steps, for the tests.
// Reed-Solomon over GF(256): the `count` correction bytes of `data`.
QByteArray correction(const QByteArray &data, int count);
// The code with one of the eight masks, whichever is best to read.
QImage encodeWithMask(const QByteArray &text, int mask);
// The standard's score for a finished code: lower is easier to read.
int penalty(const QImage &code);

} // namespace QrCode
