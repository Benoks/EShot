#include "PinnedWindow.h"

#include <QPainter>
#include <QPainterPath>
#include <QLineF>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QMenu>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>
#include <QMessageBox>
#include "ScreenshotFile.h"
#include <QDebug>
#include "../core/TranslationManager.h"
#include "CaptureInteractionPolicy.h"

static constexpr int INFO_HEIGHT = 28;
static constexpr int CLOSE_BTN_SIZE = 20;
static constexpr int HANDLE_SIZE = 8;
static constexpr double MIN_SCALE = 0.1;
static constexpr double MAX_SCALE = 5.0;

PinnedWindow::PinnedWindow(const QPixmap &pixmap, const QPoint &screenPos, qreal pixelRatio,
                           QWidget *parent)
    : QWidget(parent, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool)
    , m_pixmap(pixmap)
    , m_scale(1.0)
    , m_hovered(false)
    , m_opacity(1.0)
    , m_resizeHandle(NoHandle)
{
    setAttribute(Qt::WA_DeleteOnClose, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setMouseTracking(true);
    setCursor(Qt::OpenHandCursor);
    setToolTip(TranslationManager::tr("pinnedTip"));

    // The pixmap holds the selection at full physical resolution. Tag it with the
    // devicePixelRatio of the screen it appears on so it is displayed at the same
    // size it was captured (otherwise it renders DPR-times too large on HiDPI).
    // Under XWayland every QScreen reports the same ratio while the image
    // holds each output's native pixels, so the capture's own ratio wins.
    qreal dpr = pixelRatio;
    if (dpr <= 0.0) {
        dpr = 1.0;
        if (QScreen *screen = QGuiApplication::screenAt(screenPos))
            dpr = screen->devicePixelRatio();
        else if (QScreen *screen = QGuiApplication::primaryScreen())
            dpr = screen->devicePixelRatio();
    }
    if (dpr > 0.0)
        m_pixmap.setDevicePixelRatio(dpr);

    updateWindowSize();
    QPoint windowPos = screenPos - QPoint(1, 1);
    if (QScreen *screen = QGuiApplication::screenAt(screenPos))
        windowPos.setY(qMax(windowPos.y(), screen->availableGeometry().top()));
    move(windowPos);
    show();

    qDebug() << "[PinnedWindow] Created at" << screenPos << "size:" << m_pixmap.size();
}

PinnedWindow::~PinnedWindow()
{
    qDebug() << "[PinnedWindow] Destroyed";
}

void PinnedWindow::updateWindowSize()
{
    const QSizeF base = baseSize();
    int w = qMax(1, static_cast<int>(base.width() * m_scale));
    int h = qMax(1, static_cast<int>(base.height() * m_scale));
    setFixedSize(w + 2, h + 2);
}

void PinnedWindow::setOpacity(double opacity)
{
    m_opacity = qBound(0.1, opacity, 1.0);
    setWindowOpacity(m_opacity);
    update();
}

QRect PinnedWindow::closeButtonRect() const
{
    int x = width() - CLOSE_BTN_SIZE - 8;
    int y = (INFO_HEIGHT - CLOSE_BTN_SIZE) / 2 + 1;
    return QRect(x, y, CLOSE_BTN_SIZE, CLOSE_BTN_SIZE);
}

QRect PinnedWindow::handleRect(ResizeHandle handle) const
{
    int s = HANDLE_SIZE;
    switch (handle) {
        case TopLeft:      return QRect(0, 0, s, s);
        case TopRight:     return QRect(width() - s, 0, s, s);
        case BottomLeft:   return QRect(0, height() - s, s, s);
        case BottomRight:  return QRect(width() - s, height() - s, s, s);
        default:           return QRect();
    }
}

PinnedWindow::ResizeHandle PinnedWindow::getResizeHandle(const QPoint &pos) const
{
    if (handleRect(TopLeft).contains(pos))     return TopLeft;
    if (handleRect(TopRight).contains(pos))    return TopRight;
    if (handleRect(BottomLeft).contains(pos))  return BottomLeft;
    if (handleRect(BottomRight).contains(pos)) return BottomRight;
    return NoHandle;
}

void PinnedWindow::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    painter.fillRect(rect(), Qt::transparent);

    // Scale from the original whenever the size changes, with smooth filtering
    // so small text stays readable (a plain scaled drawPixmap is nearest-neighbour).
    const QSizeF base = baseSize();
    const QSize drawSize(qMax(1, static_cast<int>(base.width() * m_scale)),
                         qMax(1, static_cast<int>(base.height() * m_scale)));
    const qreal dpr = devicePixelRatioF();
    const QSize deviceSize = (QSizeF(drawSize) * dpr).toSize();
    const QRect target(QPoint(1, 1), drawSize);
    if (m_resizeHandle != NoHandle && deviceSize != m_pixmap.size()) {
        // Rescaling the whole image on every resize step is slow: filter on
        // the fly while a corner is dragged, the release rebuilds the copy.
        painter.save();
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawPixmap(target, m_pixmap);
        painter.restore();
    } else {
        if (deviceSize == m_pixmap.size())
            m_scaledPixmap = m_pixmap;
        else if (m_scaledPixmap.size() != deviceSize)
            m_scaledPixmap = m_pixmap.scaled(deviceSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        m_scaledPixmap.setDevicePixelRatio(dpr);
        painter.drawPixmap(target, m_scaledPixmap);
    }

    if (m_hovered) {
        // Info strip over the top of the image, only while hovered.
        QPainterPath barPath;
        barPath.addRoundedRect(QRectF(1, 1, width() - 2, INFO_HEIGHT), 3, 3);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(20, 20, 20, 190));
        painter.drawPath(barPath);

        // Close button
        QRect closeRect = closeButtonRect();
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(70, 70, 70, 200));
        painter.drawRoundedRect(closeRect, 3, 3);

        painter.setPen(QPen(QColor(200, 200, 200), 1.5));
        int m = 5;
        painter.drawLine(closeRect.left() + m, closeRect.top() + m,
                         closeRect.right() - m, closeRect.bottom() - m);
        painter.drawLine(closeRect.right() - m, closeRect.top() + m,
                         closeRect.left() + m, closeRect.bottom() - m);

        // Pin icon
        int iconX = 14;
        int iconY = INFO_HEIGHT / 2;
        painter.setPen(QPen(QColor(0, 122, 204), 1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QPoint(iconX, iconY - 2), 3, 3);
        painter.drawLine(iconX, iconY + 1, iconX, iconY + 7);

        // Size info
        QString sizeText = QString("%1x%2 (%3%)")
            .arg(qRound(base.width())).arg(qRound(base.height()))
            .arg(qRound(m_scale * 100));
        painter.setPen(QColor(180, 180, 180));
        QFont f("Segoe UI", 9);
        f.setBold(true);
        painter.setFont(f);
        painter.drawText(iconX + 8, 1, width() - iconX - 8 - CLOSE_BTN_SIZE - 14, INFO_HEIGHT,
                         Qt::AlignVCenter, sizeText);

        // Resize handles
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 122, 204, 180));
        for (int i = TopLeft; i <= BottomRight; ++i) {
            QRect hr = handleRect(static_cast<ResizeHandle>(i));
            painter.drawRoundedRect(hr, 2, 2);
        }
    }

    // Thin outline so the pin stands out from what is behind it; accent on hover.
    QPainterPath borderPath;
    borderPath.addRoundedRect(QRectF(0.5, 0.5, width() - 1, height() - 1), 3, 3);
    painter.setPen(m_hovered ? QPen(QColor(0, 122, 204), 2) : QPen(QColor(0, 0, 0, 110), 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(borderPath);
}

void PinnedWindow::updatePointer(const QPoint &pos)
{
    Qt::CursorShape shape = Qt::OpenHandCursor;
    if (m_drag != Drag::None) {
        shape = Qt::ClosedHandCursor;
    } else if (m_resizeHandle == NoHandle && m_hovered && closeButtonRect().contains(pos)) {
        shape = Qt::PointingHandCursor;
    } else {
        const ResizeHandle handle = m_resizeHandle != NoHandle ? m_resizeHandle : getResizeHandle(pos);
        if (handle == TopLeft || handle == BottomRight)
            shape = Qt::SizeFDiagCursor;
        else if (handle == TopRight || handle == BottomLeft)
            shape = Qt::SizeBDiagCursor;
    }
    if (cursor().shape() != shape)
        setCursor(shape);
}

void PinnedWindow::endDrag(const QPoint &pos)
{
    m_drag = Drag::None;
    if (m_resizeHandle != NoHandle) {
        m_resizeHandle = NoHandle;
        update(); // paint the smooth copy for the final size
    }
    updatePointer(pos);
}

void PinnedWindow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        if (m_hovered && closeButtonRect().contains(event->pos())) {
            close();
            return;
        }

        ResizeHandle handle = getResizeHandle(event->pos());
        if (handle != NoHandle) {
            m_resizeHandle = handle;
            updatePointer(event->pos());
            m_resizeStartGlobal = event->globalPosition().toPoint();
            m_resizeStartSize = QSize(width(), height());
            m_resizeStartGeometry = geometry();
            m_resizeStartScale = m_scale;
            return;
        }

        m_dragOffset = event->pos();
        m_drag = Drag::Manual;
        updatePointer(event->pos());
        // Native Wayland ignores move(); let the compositor drag the window.
        if (QGuiApplication::platformName().startsWith(QStringLiteral("wayland"))
            && windowHandle() && windowHandle()->startSystemMove())
            m_drag = Drag::System;
    }
}

void PinnedWindow::mouseMoveEvent(QMouseEvent *event)
{
    // The compositor may consume the release at the end of a system move.
    if (!(event->buttons() & Qt::LeftButton)) {
        endDrag(event->pos());
        return;
    }
    if (m_resizeHandle != NoHandle) {
        QPoint current = event->globalPosition().toPoint();
        QPoint delta = current - m_resizeStartGlobal;

        // Calculate scale per corner
        double newW, newH;
        switch (m_resizeHandle) {
            case BottomRight:
                newW = m_resizeStartSize.width() + delta.x();
                newH = m_resizeStartSize.height() + delta.y();
                break;
            case BottomLeft:
                newW = m_resizeStartSize.width() - delta.x();
                newH = m_resizeStartSize.height() + delta.y();
                break;
            case TopRight:
                newW = m_resizeStartSize.width() + delta.x();
                newH = m_resizeStartSize.height() - delta.y();
                break;
            case TopLeft:
                newW = m_resizeStartSize.width() - delta.x();
                newH = m_resizeStartSize.height() - delta.y();
                break;
            default:
                return;
        }

        // Keep aspect ratio: scale from the diagonal length ratio so both
        // axes contribute proportionally
        QLineF startDiag(0.0, 0.0, m_resizeStartSize.width(), m_resizeStartSize.height());
        QLineF newDiag(0.0, 0.0, newW, newH);
        double ratio = startDiag.length() > 0.0 ? newDiag.length() / startDiag.length() : 1.0;
        m_scale = qBound(MIN_SCALE, m_resizeStartScale * ratio, MAX_SCALE);

        updateWindowSize();
        // The dragged corner follows the mouse; the opposite one stays put.
        const bool dragLeft = m_resizeHandle == TopLeft || m_resizeHandle == BottomLeft;
        const bool dragTop = m_resizeHandle == TopLeft || m_resizeHandle == TopRight;
        if (dragLeft || dragTop)
            move(cornerResizeTopLeft(m_resizeStartGeometry, size(), dragLeft, dragTop));
        update();
        return;
    }

    if (m_drag == Drag::Manual)
        move(event->globalPosition().toPoint() - m_dragOffset);
}

void PinnedWindow::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        endDrag(event->pos());
}

void PinnedWindow::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        close();
}

void PinnedWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
    }
}

void PinnedWindow::enterEvent(QEnterEvent *event)
{
    m_hovered = true;
    if (QGuiApplication::mouseButtons() & Qt::LeftButton)
        updatePointer(event->position().toPoint());
    else
        endDrag(event->position().toPoint());
    update();
}

void PinnedWindow::leaveEvent(QEvent *event)
{
    Q_UNUSED(event);
    m_hovered = false;
    if (m_drag == Drag::None && m_resizeHandle == NoHandle)
        setCursor(Qt::OpenHandCursor);
    update();
}

void PinnedWindow::wheelEvent(QWheelEvent *event)
{
    double delta = (event->angleDelta().y() / 120.0) * 0.05;
    if (event->modifiers() & Qt::ShiftModifier) {
        // Shift + Scroll → scale (zoom)
        m_scale = qBound(MIN_SCALE, m_scale + delta, MAX_SCALE);
        updateWindowSize();
    } else {
        // Normal Scroll → opacity
        setOpacity(m_opacity + delta);
    }
    update();
}

void PinnedWindow::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);

    QAction *copyAction = menu.addAction(TranslationManager::pinnedCopy());
    connect(copyAction, &QAction::triggered, [this]() {
        QGuiApplication::clipboard()->setPixmap(m_pixmap);
    });

    QAction *saveAction = menu.addAction(TranslationManager::pinnedSave());
    connect(saveAction, &QAction::triggered, [this]() {
        const QString path = ScreenshotFile::choosePath(this, {}, {}, QStringLiteral("PNG"));
        if (!path.isEmpty() && !ScreenshotFile::write(m_pixmap, path, QStringLiteral("PNG"), 95))
            QMessageBox::warning(this, TranslationManager::errTitle(),
                                 TranslationManager::tr("errSaveFile") + QDir::toNativeSeparators(path));
    });

    menu.addSeparator();

    QAction *closeAction = menu.addAction(TranslationManager::pinnedClose());
    connect(closeAction, &QAction::triggered, this, &QWidget::close);

    menu.exec(event->globalPos());
}
