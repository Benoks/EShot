#pragma once

#include "AnnotationEngine.h"

#include <QAbstractTextDocumentLayout>
#include <QPainter>
#include <QTextDocument>

// Both the inline editor and exported labels draw from the same plain-text
// layout. Only the editor needs Qt's own caret, selection and IME painting.
namespace TextAnnotationPaint {

constexpr int Padding = 4;

inline QRect backgroundRect(const QTextDocument &document)
{
    return QRect(QPoint(-Padding, -Padding),
                 document.size().toSize() + QSize(2 * Padding, 2 * Padding));
}

inline void drawText(QPainter &painter, QTextDocument &document, const QColor &color)
{
    QAbstractTextDocumentLayout::PaintContext context;
    context.palette.setColor(QPalette::Text, color);
    document.documentLayout()->draw(&painter, context);
}

inline void drawDecoration(QPainter &painter, QTextDocument &document,
                           AnnotationEngine::TextBackground background, const QRect &box)
{
    if (background == AnnotationEngine::TextBox) {
        painter.save();
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 120));
        painter.drawRoundedRect(box, 3, 3);
        painter.restore();
    } else if (background == AnnotationEngine::TextOutline) {
        const qreal width = qMax<qreal>(1.5, document.defaultFont().pointSizeF() / 12.0);
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dy = -1; dy <= 1; ++dy) {
                if (dx == 0 && dy == 0)
                    continue;
                painter.save();
                painter.translate(dx * width, dy * width);
                drawText(painter, document, QColor(0, 0, 0, 220));
                painter.restore();
            }
        }
    }
}

} // namespace TextAnnotationPaint
