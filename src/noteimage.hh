#pragma once

#include <QJsonObject>
#include <QSize>
#include <QString>

namespace protoboard {

// Writes the image of one note at `path`: the picture at `picture` of the prototype as it was
// when the note was made, at `canvas` size, with that note's strokes, pin or frame on it. Returns ""
// when it was written, else why not. `note` is a note of the draft (Store.qml).
QString writeNoteImage(const QString &picture, const QString &path, const QJsonObject &note, const QSize &canvas);

}  // namespace protoboard
