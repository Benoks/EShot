#include <QPainter>
#include <QtTest>

#include "annotation/AnnotationEngine.h"
#include "capture/AnnotationTextEdit.h"
#include "capture/PinnedWindow.h"
#include "capture/TextStyleSettings.h"

class AnnotationUiTests : public QObject
{
    Q_OBJECT

private slots:
    void pinUsesOpenAndClosedHand()
    {
        QPixmap pixmap(240, 140);
        pixmap.fill(Qt::green);
        PinnedWindow pin(pixmap, {40, 40}, 1.0);
        const QPoint middle = pin.rect().center();
        QEnterEvent enter(middle, middle, pin.mapToGlobal(middle));
        QCoreApplication::sendEvent(&pin, &enter);
        QCOMPARE(pin.cursor().shape(), Qt::OpenHandCursor);
        const auto movePointer = [&pin](const QPoint &pos, Qt::MouseButtons buttons = {}) {
            QMouseEvent move(QEvent::MouseMove, pos, pin.mapToGlobal(pos), Qt::NoButton, buttons, {});
            QCoreApplication::sendEvent(&pin, &move);
        };
        QTest::mousePress(&pin, Qt::LeftButton, {}, middle);
        QCOMPARE(pin.cursor().shape(), Qt::ClosedHandCursor);
        movePointer(QPoint(3, 3), Qt::LeftButton);
        QCOMPARE(pin.cursor().shape(), Qt::ClosedHandCursor);
        QTest::mouseRelease(&pin, Qt::LeftButton, {}, middle);
        QCOMPARE(pin.cursor().shape(), Qt::OpenHandCursor);
        movePointer(QPoint(2, 2));
        QCOMPARE(pin.cursor().shape(), Qt::SizeFDiagCursor);
        QTest::mousePress(&pin, Qt::LeftButton, {}, QPoint(2, 2));
        QCOMPARE(pin.cursor().shape(), Qt::SizeFDiagCursor);
        QTest::mouseRelease(&pin, Qt::LeftButton, {}, QPoint(2, 2));
        movePointer(QPoint(pin.width() - 18, 13));
        QCOMPARE(pin.cursor().shape(), Qt::PointingHandCursor);
    }

    void liveStyleMatchesThePlacedLabel_data()
    {
        QTest::addColumn<int>("background");
        QTest::addColumn<bool>("empty");
        for (const auto mode : {AnnotationEngine::TextBox, AnnotationEngine::TextPlain,
                                AnnotationEngine::TextOutline}) {
            QTest::addRow("empty-%d", int(mode)) << int(mode) << true;
            QTest::addRow("typed-%d", int(mode)) << int(mode) << false;
        }
    }

    void liveStyleMatchesThePlacedLabel()
    {
        QFETCH(int, background);
        QFETCH(bool, empty);
        // Use the same widget for both renders. On X11 a standalone QImage
        // can use different font antialiasing from the on-screen canvas.
        struct Canvas : QWidget {
            AnnotationEngine engine;
            void paintEvent(QPaintEvent *) override
            {
                QPainter painter(this);
                engine.render(&painter, {});
            }
        } canvas;
        canvas.setFixedSize(320, 180);
        canvas.setAutoFillBackground(true);
        QPalette colors = canvas.palette();
        colors.setColor(QPalette::Window, Qt::white);
        canvas.setPalette(colors);
        AnnotationTextEdit editor(&canvas);
        editor.setFocusPolicy(Qt::NoFocus);
        editor.setGeometry(20, 20, 285, 140);
        const QString label = empty ? QStringLiteral("Aa") : QStringLiteral("Label\nİkinci");
        if (!empty)
            editor.setPlainText(label);
        auto &engine = canvas.engine;
        engine.setTextBackground(static_cast<AnnotationEngine::TextBackground>(background));
        engine.setTextFontFamily(QApplication::font().family());
        engine.setTextFontSize(19);
        engine.setTextBold(false);
        engine.setColor(QColor("#d43231"));
        editor.setTextStyle(engine.currentTextStyle());
        canvas.show();
        QCoreApplication::processEvents();
        QCOMPARE(editor.toPlainText(), empty ? QString() : label);

        const QImage preview = canvas.grab().toImage();
        editor.hide();
        QVERIFY(preview != canvas.grab().toImage());
        engine.addTextAnnotation(QPoint(24, 24), label);
        QCOMPARE(preview, canvas.grab().toImage());
    }

    void textStyleSurvivesRestart()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("style.ini");
        {
            QSettings settings(path, QSettings::IniFormat);
            auto style = TextStyleSettings::read(settings, Qt::red);
            QCOMPARE(style.color, QColor(Qt::red));
            style.fontFamily = QStringLiteral("Example Font");
            style.fontSize = 29;
            style.bold = false;
            style.background = AnnotationEngine::TextOutline;
            style.color = QColor("#23adbc");
            TextStyleSettings::write(settings, style);
        }
        QSettings reopened(path, QSettings::IniFormat);
        const auto style = TextStyleSettings::read(reopened, Qt::yellow);
        QCOMPARE(style.fontFamily, QStringLiteral("Example Font"));
        QCOMPARE(style.fontSize, 29);
        QVERIFY(!style.bold);
        QCOMPARE(style.background, AnnotationEngine::TextOutline);
        QCOMPARE(style.color, QColor("#23adbc"));
        reopened.setValue("annotationText/background", 9);
        reopened.setValue("annotationText/color", "bad input");
        reopened.setValue("annotationText/fontSize", -1);
        const auto safe = TextStyleSettings::read(reopened, Qt::green);
        QCOMPARE(safe.background, AnnotationEngine::TextBox);
        QCOMPARE(safe.color, QColor(Qt::green));
        QCOMPARE(safe.fontSize, 18);
    }
};

QTEST_MAIN(AnnotationUiTests)
#include "AnnotationUiTests.moc"
