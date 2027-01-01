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

constexpr double kBadgeSize = 24;

// As NoteBadge.qml: the number, in a drop with its top left at `corner` and one of its corners
// pointing at what it is of.
void drawBadge(QPainter *painter, const QJsonObject &note, const QPointF &corner, bool tipRight, bool tipTop) {
    constexpr double size = kBadgeSize;
    const QColor color(note.value(QStringLiteral("color")).toString());
    const QRectF box(corner, QSizeF(size, size));
    QPainterPath drop;
    drop.addEllipse(box);
    QPainterPath tip;
    tip.addRoundedRect(QRectF(tipRight ? box.center().x() : box.left(), tipTop ? box.top() : box.center().y(), size / 2, size / 2), 2, 2);
    drop = drop.united(tip);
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

// At its spot, up and to the right of it unless the canvas ends there (Style.pinBadge()).
void drawPin(QPainter *painter, const QJsonObject &note, double width) {
    const double x = note.value(QStringLiteral("x")).toDouble(), y = note.value(QStringLiteral("y")).toDouble();
    const bool tipRight = x + kBadgeSize > width && x >= kBadgeSize;
    const bool tipTop = y < kBadgeSize;
    drawBadge(painter, note, {tipRight ? x - kBadgeSize : x, tipTop ? y : y - kBadgeSize}, tipRight, tipTop);
}

// The frame round each element (Style.elementFrame()), and the badge at the first's
// (Style.elementBadge()).
void drawElements(QPainter *painter, const QJsonObject &note, const QSize &canvas) {
    constexpr double line = 2;
    const auto frameOf = [&](const QJsonValue &element) {
        const QJsonArray box = element.toObject().value(QStringLiteral("box")).toArray();
        return QRectF(box.at(0).toDouble(), box.at(1).toDouble(), box.at(2).toDouble(), box.at(3).toDouble())
                   .adjusted(-line, -line, line, line)
            & QRectF(QPointF(), canvas);
    };
    const QJsonArray elements = note.value(QStringLiteral("elements")).toArray();
    painter->setPen(QPen(QColor(note.value(QStringLiteral("color")).toString()), line, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    painter->setBrush(Qt::NoBrush);
    for (const QJsonValue &element : elements) {
        painter->drawRect(frameOf(element).adjusted(line / 2, line / 2, -line / 2, -line / 2));
    }
    const QRectF frame = frameOf(elements.at(0));
    const bool over = frame.top() >= kBadgeSize;
    const bool under = !over && frame.bottom() + kBadgeSize <= canvas.height();
    const bool tipRight = frame.left() + kBadgeSize > canvas.width() && frame.left() >= kBadgeSize;
    drawBadge(painter, note, {tipRight ? frame.left() - kBadgeSize : frame.left(),
                              over ? frame.top() - kBadgeSize : under ? frame.bottom() : frame.top()}, tipRight, !over);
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
    } else if (note.value(QStringLiteral("kind")).toString() == QLatin1String("element")) {
        drawElements(&painter, note, canvas);
    } else {
        drawStrokes(&painter, note.value(QStringLiteral("strokes")).toArray());
    }
    painter.end();
    QImageWriter writer(path, "png");
    return writer.write(image) ? QString() : QStringLiteral("cannot write %1: %2").arg(path, writer.errorString());
}

}  // namespace protoboard
