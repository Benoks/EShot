#include "AnnotationTextEdit.h"
#include "annotation/TextAnnotationPaint.h"

#include <QScrollBar>

AnnotationTextEdit::AnnotationTextEdit(QWidget *parent)
    : QTextEdit(parent), m_sample(new QTextDocument(this))
{
    setAcceptRichText(false);
    setLineWrapMode(QTextEdit::NoWrap);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFrameShape(QFrame::NoFrame);
    // The editor starts one padding width before the label's anchor so its
    // viewport includes the entire translucent box and the outline.
    document()->setDocumentMargin(document()->documentMargin() + TextAnnotationPaint::Padding);
    m_sample->setDocumentMargin(document()->documentMargin());
    m_sample->setPlainText(QStringLiteral("Aa"));
    setStyleSheet(QStringLiteral("QTextEdit { background: transparent; border: none; padding: 0; }"));
    viewport()->setAutoFillBackground(false);
}

void AnnotationTextEdit::setTextStyle(const AnnotationEngine::TextStyle &style)
{
    QFont textFont(style.fontFamily, style.fontSize);
    textFont.setBold(style.bold);
    setFont(textFont);
    m_sample->setDefaultFont(textFont);
    QPalette colors = palette();
    colors.setColor(QPalette::Text, style.color);
    setPalette(colors);
    m_background = style.background;
    viewport()->update();
}

QTextDocument *AnnotationTextEdit::previewDocument() const
{
    // Never insert the sample into the editable text, the undo stack or the capture.
    return document()->isEmpty() ? m_sample : document();
}

QSize AnnotationTextEdit::contentSize() const
{
    const auto *doc = previewDocument();
    return QSizeF(doc->idealWidth(), doc->size().height()).toSize();
}

void AnnotationTextEdit::paintEvent(QPaintEvent *event)
{
    {
        QPainter painter(viewport());
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(-horizontalScrollBar()->value(), -verticalScrollBar()->value());
        auto *doc = previewDocument();
        TextAnnotationPaint::drawDecoration(painter, *doc, m_background, QRect(QPoint(), contentSize()));
        if (doc == m_sample)
            TextAnnotationPaint::drawText(painter, *doc, palette().color(QPalette::Text));
    }
    QTextEdit::paintEvent(event);
}
