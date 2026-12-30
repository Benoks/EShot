#pragma once

#include "annotation/AnnotationEngine.h"

#include <QTextEdit>

class AnnotationTextEdit final : public QTextEdit
{
public:
    explicit AnnotationTextEdit(QWidget *parent = nullptr);
    void setTextStyle(const AnnotationEngine::TextStyle &style);
    QSize contentSize() const;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QTextDocument *previewDocument() const;
    AnnotationEngine::TextBackground m_background = AnnotationEngine::TextBox;
    QTextDocument *m_sample;
};
