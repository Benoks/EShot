#ifndef ANNOTATIONTOOLBAR_H
#define ANNOTATIONTOOLBAR_H

#include <QWidget>
#include <QHBoxLayout>
#include <QPushButton>
#include <QMap>
#include <QColor>
#include <QStringList>
#include <QSlider>
#include <QLabel>
#include <QFontComboBox>
#include <QSpinBox>

class AnnotationToolbar : public QWidget {
    Q_OBJECT

public:
    explicit AnnotationToolbar(QWidget *parent = nullptr);
    ~AnnotationToolbar();

    void refreshTools();
    void refreshToolTips();
    void selectTool(int toolId);
    void setUndoEnabled(bool enabled);
    void setRedoEnabled(bool enabled);
    void setColor(const QColor &color);
    void chooseColor(const QColor &color);
    void setSelectionLocked(bool locked);
    bool hasVisibleTools() const;

signals:
    void toolSelected(int toolId);
    void undoRequested();
    void redoRequested();
    void colorChanged(const QColor &color);
    void modalDialogClosed();
    void penWidthChanged(int width);
    void textFontFamilyChanged(const QString &family);
    void textFontSizeChanged(int size);
    void eyedropperRequested();
    void lockToggled(bool locked);
    void ocrRequested();
    void uploadRequested();
    void googleLensRequested();
    // The record button: opens the recording drawer (GIF or video).
    void recordRequested();

private slots:
    void onToolButtonClicked();
    void onActionButtonClicked();
    void onColorButtonClicked();
    void onEyedropperClicked();
    void onLockClicked();

protected:
    // Draws one rounded bar behind each run of buttons between separators,
    // so the toolbar reads as three groups: tools, colour/edit, share.
    void paintEvent(QPaintEvent *event) override;

private:
    void setupUI();
    void applyStyles();
    void applyContrastStyles();
    QString colorButtonStyle(const QColor &color) const;
    QString separatorStyle() const;
    void updateDynamicOptionVisibility();
    QPushButton* createToolButton(const QString &iconPath, const QString &tooltip,
                                  int toolId, const QString &settingsKey);
    QPushButton* createActionButton(const QString &iconPath, const QString &tooltip,
                                    const QString &action);
    QPushButton* createColorButton(const QColor &color);
    QWidget* createSeparator();

    bool isToolVisible(const QString &key) const;
    bool isControlVisible(const QString &key) const;

    QHBoxLayout *m_layout;
    QMap<int, QPushButton*> m_toolButtons;
    QMap<QString, QPushButton*> m_actionButtons;
    QMap<QString, QWidget*> m_optionalControls;
    QPushButton *m_colorButton;
    QSlider *m_widthSlider;
    int m_currentToolId;
    QColor m_currentColor;
    QStringList m_visibleTools;
    QStringList m_visibleControls;

    // New: Eyedropper
    QPushButton *m_eyedropperButton;

    // New: Selection lock
    QPushButton *m_lockButton;
    bool m_selectionLocked;

    // Text options
    QWidget *m_textOptionsWidget;
    QFontComboBox *m_textFontCombo;
    QSpinBox *m_textSizeSpin;

    // Undo/Redo button references
    QPushButton *m_undoButton;
    QPushButton *m_redoButton;

    // OCR and upload
    QPushButton *m_ocrButton;
    QPushButton *m_uploadButton;
    QPushButton *m_lensButton;
    bool m_highContrast = false;
    QPushButton *m_videoButton;
};

#endif
