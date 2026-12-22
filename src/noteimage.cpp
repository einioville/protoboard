#include "noteimage.hh"

#include <QColor>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QJsonArray>
#include <QPainter>
#include <QPainterPath>

namespace protoboard {

namespace {

// As AnnotationLayer.qml draws them on the stage.
void drawStrokes(QPainter *painter, const QJsonArray &strokes) {
    painter->setBrush(Qt::NoBrush);
    for (const QJsonValue &value : strokes) {
        const QJsonObject stroke = value.toObject();
        const QJsonArray points = stroke.value(QStringLiteral("points")).toArray();
        QPolygonF line;
        for (qsizetype i = 0; i + 1 < points.size(); i += 2) {
            line << QPointF(points.at(i).toDouble(), points.at(i + 1).toDouble());
        }
        painter->setPen(QPen(QColor(stroke.value(QStringLiteral("color")).toString()),
                             stroke.value(QStringLiteral("width")).toDouble(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->drawPolyline(line);
    }
}

// As NoteBadge.qml: the number, in a drop with a corner at the spot, the lower left one unless
// the canvas ends there (Style.pinBadge()).
void drawPin(QPainter *painter, const QJsonObject &note, double width) {
    constexpr double size = 24;
    const QColor color(note.value(QStringLiteral("color")).toString());
    const double x = note.value(QStringLiteral("x")).toDouble(), y = note.value(QStringLiteral("y")).toDouble();
    const bool tipRight = x + size > width && x >= size;
    const bool tipTop = y < size;
    const QRectF box(tipRight ? x - size : x, tipTop ? y : y - size, size, size);
    QPainterPath drop;
    drop.addEllipse(box);
    QPainterPath corner;
    corner.addRoundedRect(QRectF(tipRight ? box.center().x() : box.left(), tipTop ? box.top() : box.center().y(), size / 2, size / 2), 2, 2);
    drop = drop.united(corner);
    painter->setPen(QPen(QColor(0, 0, 0, 140), 1));
    painter->setBrush(color);
    painter->drawPath(drop);
    QFont font;
    font.setPixelSize(13);
    font.setBold(true);
    painter->setFont(font);
    painter->setPen(color.lightnessF() > 0.6 ? QColor(0x11, 0x11, 0x11) : QColor(Qt::white));
    painter->drawText(box, Qt::AlignCenter, QString::number(note.value(QStringLiteral("n")).toInt()));
}

}  // namespace

QString writeNoteImage(const QString &picture, const QString &path, const QJsonObject &note, const QSize &canvas) {
    QImageReader reader(picture);
    QImage image = reader.read();
    if (image.isNull()) {
        return QStringLiteral("cannot read %1: %2").arg(picture, reader.errorString());
    }
    // A picture has the screen's pixels; a note's coordinates, and its image, the canvas's.
    image.setDevicePixelRatio(1);
    if (image.size() != canvas) {
        image = image.scaled(canvas, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    image.convertTo(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    if (note.value(QStringLiteral("kind")).toString() == QLatin1String("pin")) {
        drawPin(&painter, note, canvas.width());
    } else {
        drawStrokes(&painter, note.value(QStringLiteral("strokes")).toArray());
    }
    painter.end();
    QImageWriter writer(path, "png");
    return writer.write(image) ? QString() : QStringLiteral("cannot write %1: %2").arg(path, writer.errorString());
}

}  // namespace protoboard
