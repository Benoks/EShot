#include <QtTest>
#include <QPainter>

#include "annotation/AnnotationEngine.h"
#include "annotation/ImageEffects.h"

class AnnotationEngineTests : public QObject {
    Q_OBJECT

private slots:
    void draggingRedactionKeepsOnePreview()
    {
        for (auto tool : {AnnotationEngine::Pixelate, AnnotationEngine::Blur}) {
            AnnotationEngine engine;
            QPixmap screen(640, 360);
            screen.fill(Qt::darkGreen);
            engine.setScreenSnapshot(screen);
            engine.setCurrentTool(tool);
            engine.beginDraw({0, 0});
            QPixmap out = screen;
            QPainter painter(&out);
            for (int i = 0; i < 65; ++i) {
                engine.continueDraw({560 + i, 350});
                engine.render(&painter, {});
            }
            QCOMPARE(engine.m_redactionCache.size(), 0);
            QVERIFY(!engine.m_previewPixmap.isNull());
            const QString key = engine.m_previewKey;
            const qint64 pixmapKey = engine.m_previewPixmap.cacheKey();
            engine.endDraw({624, 350});
            engine.render(&painter, {});
            QVERIFY(engine.m_previewPixmap.isNull());
            QCOMPARE(engine.m_redactionCache.size(), 1);
            const QPixmap *cached = engine.m_redactionCache.object(key);
            QVERIFY(cached);
            QCOMPARE(cached->cacheKey(), pixmapKey);
            engine.releaseScreenSnapshot();
            QCOMPARE(engine.m_redactionCache.totalCost(), 0);
        }
    }

    void wheelUsesTheSelectedStrokeAndIgnoresOtherTools()
    {
        AnnotationEngine engine;
        engine.setCurrentTool(AnnotationEngine::Arrow);
        engine.beginDraw({10, 10});
        engine.setPenWidth(8);
        engine.endDraw({100, 100});
        engine.setPenWidth(3);
        engine.setSelectedIndex(0);
        QCOMPARE(engine.wheelStrokeWidth(), 8);
        engine.setSelectedIndex(-1);
        QCOMPARE(engine.wheelStrokeWidth(), 3);
        engine.setCurrentTool(AnnotationEngine::Text);
        QCOMPARE(engine.wheelStrokeWidth(), 0);
    }

    void rotatesRectangleAroundItsCenter();
    void undoRedoRestoresRotationAngle();
    void rotatedTextHitTestingUsesTransformedBounds();
    void textHitTestingDoesNotExtendBeyondVisibleBackground();
    void textStretchAnchorsTheOppositeCornerAndSupportsUndoRedo();
    void shiftConstrainedCircleBoundsMatchTheRenderedCircle();
    void shiftConstrainedHighlighterSnapsToItsDominantAxis();
    void exposesOnlyRequestedAnnotationTypesAsRotatable();
    void releasesScreenSnapshotExplicitly();
    void capsUndoHistoryAtTwoHundredActions();
    void evictingOldestActionKeepsRemainingHistory();
    void blurKeepsTheIntensityItWasDrawnWith();
    void finalBlurSamplesTheScreenshotNotEarlierAnnotations();
    void scaledTextHitTestingMatchesTheVisibleBackground();
    void resizingRotatedTextStartsWithoutAJump();
    void undoRedoOfRemovalKeepsSelectionOnTheSameAnnotation();
    void shiftConstrainedCircleHitTestingUsesTheRenderedCircle();
    void clearResetsInProgressGestures();
    void switchingToolMidStrokeFinishesTheStroke();
    void pixelateAveragesEachBlock();
    void pixelateGridStaysFixedWhenTheRegionMoves();
    void smoothBlurKeepsFlatColoursAndSoftensEdges();
    void blurAndPixelateAreDifferentTools();
    void editingTextIsOneUndoStep();
    void emptyingTextRemovesIt();
    void recolouringAndDeletingCanBeUndone();
    void textStyleIsStoredPerLabel();
    void countersNumberFromTheStartValue();
    void counterNumberingStaysConsistentAfterUndoAndErase();
    void counterClickHasNoPointer();
    void counterDragAddsAPointerThatIsPartOfTheCounter();
    void counterPointerMovesAndUndoesWithTheCounter();
    void counterPointerRendersInTheExportedImage();
    void arrowShaftStaysBehindTheTip_data();
    void arrowShaftStaysBehindTheTip();
    void thickArrowWingsCanBeSelectedAndErased();
    void strokeBoundsFollowDrawingAndMovement();
    void quickSettingsReflectOnlyTheSelectedObject();
    void duplicateStaysInsideTheSelection();
    void counterSizeIsStoredPerCounter();
    void shiftSnapsLinesAndArrowsTo45Degrees();
    void shiftTurnsAPenStrokeIntoAStraightLine();
    void altDrawsBoxesFromTheirCenter();
    void resizingABoxKeepsTheOppositeCornerAndUndoes();
    void resizingARotatedBoxKeepsTheOppositeCornerOnScreen();
    void lineEndsFollowTheMouseAlsoWhenRotated();
    void counterPointerTipCanBeDragged();
    void propertyEditsFoldIntoOneUndoStepPerDrag();
    void filledShapesAreHitInside();
    void duplicatesAreShiftedAndContinueCounterNumbers();
    void labelBeingEditedFollowsRemovalsAndUndo();
    void boxesDraggedUpOrLeftKeepTheirSize();
    void undoDuringAShapeResizeEndsTheGesture();
    void paintedBoundsCoverEverythingAnAnnotationDraws();
    void textBoundsFollowEditsOfTheLabel();
};

namespace {
QPointF handlePosition(const AnnotationEngine &engine, int index, AnnotationEngine::ShapeHandle handle)
{
    for (const AnnotationEngine::ShapeHandlePoint &point : engine.shapeHandlesOf(index)) {
        if (point.handle == handle)
            return point.position;
    }
    return QPointF(-1000, -1000);
}

bool near(const QPointF &a, const QPointF &b, qreal tolerance = 1.01)
{
    return QLineF(a, b).length() <= tolerance;
}
}

void AnnotationEngineTests::rotatesRectangleAroundItsCenter()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.beginDraw(QPoint(10, 10));
    engine.endDraw(QPoint(50, 30));

    engine.rotateAnnotation(0, 90.0);

    QCOMPARE(engine.rotatedBoundingRectOf(0), QRectF(20, 0, 21, 41));
}

void AnnotationEngineTests::undoRedoRestoresRotationAngle()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Line);
    engine.beginDraw(QPoint(10, 10));
    engine.endDraw(QPoint(50, 10));
    const QRectF originalBounds = engine.rotatedBoundingRectOf(0);

    engine.rotateAnnotation(0, 90.0);
    const QRectF rotatedBounds = engine.rotatedBoundingRectOf(0);
    QVERIFY(rotatedBounds != originalBounds);

    engine.undo();
    QCOMPARE(engine.rotatedBoundingRectOf(0), originalBounds);

    engine.redo();
    QCOMPARE(engine.rotatedBoundingRectOf(0), rotatedBounds);
}

void AnnotationEngineTests::rotatedTextHitTestingUsesTransformedBounds()
{
    AnnotationEngine engine;
    engine.addTextAnnotation(QPoint(40, 40), QStringLiteral("Rotate me"));
    engine.rotateAnnotation(0, 45.0);

    const QPoint hitPoint = engine.rotatedBoundingRectOf(0).center().toPoint();
    QCOMPARE(engine.findAnnotationAt(hitPoint), 0);
}

void AnnotationEngineTests::textHitTestingDoesNotExtendBeyondVisibleBackground()
{
    AnnotationEngine engine;
    engine.addTextAnnotation(QPoint(100, 100), QStringLiteral("bu text"));

    const QRect visibleBounds = engine.boundingRectOf(0);
    QVERIFY(!visibleBounds.contains(QPoint(visibleBounds.left() - 5, visibleBounds.top() - 5)));
    QCOMPARE(engine.findAnnotationAt(QPoint(visibleBounds.left() - 5,
                                            visibleBounds.top() - 5)), -1);
}

void AnnotationEngineTests::textStretchAnchorsTheOppositeCornerAndSupportsUndoRedo()
{
    AnnotationEngine engine;
    engine.setTextFontSize(18);
    engine.addTextAnnotation(QPoint(100, 100), QStringLiteral("Resize me"));
    const QRectF originalBounds = engine.rotatedBoundingRectOf(0);
    const QRectF stretchedBounds(originalBounds.left() - 30, originalBounds.top() - 12,
                                 originalBounds.width() + 30, originalBounds.height() + 12);
    // QTextDocument font metrics differ slightly between supported Qt builds.
    // The resize contract is preserved when all four bounds remain within one
    // logical pixel of the requested geometry.
    const auto nearlyEqualBounds = [](const QRectF &actual, const QRectF &expected) {
        return qAbs(actual.left() - expected.left()) <= 1.0
            && qAbs(actual.top() - expected.top()) <= 1.0
            && qAbs(actual.width() - expected.width()) <= 1.0
            && qAbs(actual.height() - expected.height()) <= 1.0;
    };

    engine.beginTextResize(0);
    engine.resizeTextAnnotation(0, stretchedBounds);
    engine.endTextResize();
    QVERIFY(nearlyEqualBounds(engine.rotatedBoundingRectOf(0), stretchedBounds));

    engine.undo();
    QCOMPARE(engine.rotatedBoundingRectOf(0), originalBounds);

    engine.redo();
    QVERIFY(nearlyEqualBounds(engine.rotatedBoundingRectOf(0), stretchedBounds));
}

void AnnotationEngineTests::shiftConstrainedCircleBoundsMatchTheRenderedCircle()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Circle);
    engine.setShiftHeld(true);
    engine.beginDraw(QPoint(10, 10));
    engine.endDraw(QPoint(60, 40));

    QCOMPARE(engine.rotatedBoundingRectOf(0), QRectF(10, 10, 31, 31));
}

void AnnotationEngineTests::shiftConstrainedHighlighterSnapsToItsDominantAxis()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Highlighter);
    engine.setShiftHeld(true);
    engine.beginDraw(QPoint(10, 10));
    engine.continueDraw(QPoint(40, 28));
    engine.endDraw(QPoint(60, 34));

    QCOMPARE(engine.rotatedBoundingRectOf(0), QRectF(10, 10, 51, 1));
}

void AnnotationEngineTests::exposesOnlyRequestedAnnotationTypesAsRotatable()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.beginDraw(QPoint(0, 0));
    engine.endDraw(QPoint(20, 20));
    QVERIFY(engine.isRotatable(0));

    engine.setCurrentTool(AnnotationEngine::Pen);
    engine.beginDraw(QPoint(40, 0));
    engine.endDraw(QPoint(60, 20));
    QVERIFY(!engine.isRotatable(1));
}

void AnnotationEngineTests::releasesScreenSnapshotExplicitly()
{
    AnnotationEngine engine;
    engine.setScreenSnapshot(QPixmap(1920, 1080));
    QVERIFY(!engine.screenSnapshot().isNull());

    engine.releaseScreenSnapshot();

    QVERIFY(engine.screenSnapshot().isNull());
}

void AnnotationEngineTests::capsUndoHistoryAtTwoHundredActions()
{
    AnnotationEngine engine;
    for (int i = 0; i < 201; ++i)
        engine.addTextAnnotation(QPoint(i, i), QString::number(i));

    for (int i = 0; i < 200; ++i)
        engine.undo();

    QVERIFY(!engine.canUndo());
    QVERIFY(engine.hasAnnotations());
}

void AnnotationEngineTests::evictingOldestActionKeepsRemainingHistory()
{
    AnnotationEngine engine;
    for (int i = 0; i < 201; ++i)
        engine.addTextAnnotation(QPoint(i, i), QString::number(i));

    // Only the oldest entry is dropped; the other 199 undos stay available.
    for (int i = 0; i < 199; ++i)
        engine.undo();
    QVERIFY(engine.canUndo());
    engine.undo();
    QVERIFY(!engine.canUndo());
    QVERIFY(engine.canRedo());
}

namespace {
QPixmap gradientSnapshot()
{
    QImage image(200, 200, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            image.setPixelColor(x, y, QColor(x, y, (x * y) % 256));
    }
    return QPixmap::fromImage(image);
}

QImage renderEngine(AnnotationEngine &engine, const QPixmap &base, const QPoint &offset = QPoint())
{
    QPixmap result = base;
    QPainter painter(&result);
    engine.render(&painter, offset);
    painter.end();
    return result.toImage();
}

void drawBlur(AnnotationEngine &engine, const QRect &rect)
{
    engine.setCurrentTool(AnnotationEngine::Blur);
    engine.beginDraw(rect.topLeft());
    engine.endDraw(rect.bottomRight());
}
}

void AnnotationEngineTests::blurKeepsTheIntensityItWasDrawnWith()
{
    const QPixmap snapshot = gradientSnapshot();
    AnnotationEngine reference;
    reference.setScreenSnapshot(snapshot);
    reference.setBlurIntensity(8);
    drawBlur(reference, QRect(0, 0, 64, 64));

    AnnotationEngine engine;
    engine.setScreenSnapshot(snapshot);
    engine.setBlurIntensity(8);
    drawBlur(engine, QRect(0, 0, 64, 64));
    engine.setBlurIntensity(64);

    QCOMPARE(renderEngine(engine, snapshot), renderEngine(reference, snapshot));
}

void AnnotationEngineTests::finalBlurSamplesTheScreenshotNotEarlierAnnotations()
{
    QPixmap snapshot(200, 200);
    snapshot.fill(Qt::blue);
    AnnotationEngine engine;
    engine.setScreenSnapshot(snapshot);
    engine.setColor(Qt::red);
    engine.setCurrentTool(AnnotationEngine::SemiRect);
    engine.beginDraw(QPoint(40, 40));
    engine.endDraw(QPoint(80, 80));
    drawBlur(engine, QRect(20, 20, 100, 100));

    // Mirror getSelectedPixmap(): crop the selection and render with -topLeft.
    const QRect selection(10, 10, 150, 150);
    const QImage result = renderEngine(engine, snapshot.copy(selection), -selection.topLeft());
    QCOMPARE(result.pixelColor(QPoint(60, 60) - selection.topLeft()), QColor(Qt::blue));
}

void AnnotationEngineTests::scaledTextHitTestingMatchesTheVisibleBackground()
{
    AnnotationEngine engine;
    engine.addTextAnnotation(QPoint(100, 100), QStringLiteral("Scale me"));
    const QRectF original = engine.rotatedBoundingRectOf(0);

    engine.beginTextResize(0);
    engine.resizeTextAnnotation(0, QRectF(original.topLeft(), original.size() * 2.0));
    engine.endTextResize();
    const QRect scaled = engine.boundingRectOf(0);

    // Inside the scaled background but beyond the unscaled one.
    QCOMPARE(engine.findAnnotationAt(scaled.bottomRight() - QPoint(4, 4)), 0);
    QCOMPARE(engine.findAnnotationAt(scaled.bottomRight() + QPoint(20, 20)), -1);
}

void AnnotationEngineTests::resizingRotatedTextStartsWithoutAJump()
{
    AnnotationEngine engine;
    engine.addTextAnnotation(QPoint(100, 100), QStringLiteral("Rotated text"));
    engine.rotateAnnotation(0, 90.0);
    const QRectF startBounds = engine.rotatedBoundingRectOf(0);

    engine.beginTextResize(0);
    engine.resizeTextAnnotation(0, startBounds);
    QVERIFY(qAbs(engine.rotatedBoundingRectOf(0).left() - startBounds.left()) <= 1.0);
    QVERIFY(qAbs(engine.rotatedBoundingRectOf(0).top() - startBounds.top()) <= 1.0);
    QVERIFY(qAbs(engine.rotatedBoundingRectOf(0).width() - startBounds.width()) <= 1.0);
    QVERIFY(qAbs(engine.rotatedBoundingRectOf(0).height() - startBounds.height()) <= 1.0);

    // Dragging the bottom-right corner of the on-screen box grows the text
    // into that box instead of reinterpreting it as the unrotated background.
    const QRectF grown(startBounds.topLeft(), startBounds.size() * 2.0);
    engine.resizeTextAnnotation(0, grown);
    engine.endTextResize();
    const QRectF actual = engine.rotatedBoundingRectOf(0);
    QVERIFY(qAbs(actual.left() - grown.left()) <= 2.0);
    QVERIFY(qAbs(actual.top() - grown.top()) <= 2.0);
    QVERIFY(qAbs(actual.width() - grown.width()) <= 2.0);
    QVERIFY(qAbs(actual.height() - grown.height()) <= 2.0);
    QCOMPARE(engine.rotationDegreesOf(0), 90.0);
}

void AnnotationEngineTests::undoRedoOfRemovalKeepsSelectionOnTheSameAnnotation()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.beginDraw(QPoint(10, 10));
    engine.endDraw(QPoint(40, 40));
    engine.beginDraw(QPoint(100, 100));
    engine.endDraw(QPoint(140, 140));

    engine.setSelectedIndex(1);
    QVERIFY(engine.eraseAnnotationAt(QPoint(10, 20)));
    QCOMPARE(engine.selectedIndex(), 0);

    engine.undo();
    QCOMPARE(engine.selectedIndex(), 1);
    engine.redo();
    QCOMPARE(engine.selectedIndex(), 0);

    engine.undo();
    engine.setSelectedIndex(0);
    engine.redo();
    QCOMPARE(engine.selectedIndex(), -1);
}

void AnnotationEngineTests::shiftConstrainedCircleHitTestingUsesTheRenderedCircle()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Circle);
    engine.setShiftHeld(true);
    engine.beginDraw(QPoint(10, 10));
    engine.endDraw(QPoint(60, 40));

    // The rendered circle spans 10..40; its right edge is at x = 40.
    QCOMPARE(engine.findAnnotationAt(QPoint(40, 25)), 0);
    QCOMPARE(engine.findAnnotationAt(QPoint(60, 25)), -1);
}

void AnnotationEngineTests::clearResetsInProgressGestures()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.beginDraw(QPoint(10, 10));
    engine.endDraw(QPoint(40, 40));
    engine.beginMove(0);
    engine.moveAnnotation(0, QPoint(5, 5));

    engine.clear();
    engine.beginDraw(QPoint(100, 100));
    engine.endDraw(QPoint(150, 150));
    const QRectF drawnBounds = engine.rotatedBoundingRectOf(0);

    engine.moveAnnotation(0, QPoint(5, 5));
    engine.endMove();
    engine.undo();
    QCOMPARE(engine.rotatedBoundingRectOf(0), drawnBounds);
}

void AnnotationEngineTests::switchingToolMidStrokeFinishesTheStroke()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.beginDraw(QPoint(10, 10));
    engine.continueDraw(QPoint(50, 50));

    engine.setCurrentTool(AnnotationEngine::Pen);
    QVERIFY(engine.hasAnnotations());
    QVERIFY(engine.canUndo());

    // The stale release from the old gesture must not create a pen stroke.
    engine.endDraw(QPoint(80, 80));
    engine.undo();
    QVERIFY(!engine.hasAnnotations());
}

void AnnotationEngineTests::pixelateAveragesEachBlock()
{
    // A 4x4 block with one white and three black columns averages to 64 grey,
    // instead of taking the colour of a single sampled pixel.
    QImage image(8, 4, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::black);
    for (int y = 0; y < 4; ++y)
        image.setPixelColor(0, y, Qt::white);
    const QImage result = ImageEffects::pixelate(image, 4);
    QCOMPARE(result.pixelColor(0, 0), QColor(64, 64, 64));
    QCOMPARE(result.pixelColor(3, 3), QColor(64, 64, 64));
    QCOMPARE(result.pixelColor(4, 0), QColor(Qt::black));
}

void AnnotationEngineTests::pixelateGridStaysFixedWhenTheRegionMoves()
{
    const QImage full = gradientSnapshot().toImage();
    const QImage whole = ImageEffects::pixelate(full, 10);
    // A region cut at an odd offset keeps the blocks of the full image.
    const QRect region(7, 13, 60, 40);
    const QImage part = ImageEffects::pixelate(full.copy(region), 10, region.topLeft());
    QCOMPARE(part.pixelColor(20, 20), whole.pixelColor(region.topLeft() + QPoint(20, 20)));

    AnnotationEngine engine;
    engine.setScreenSnapshot(gradientSnapshot());
    engine.setCurrentTool(AnnotationEngine::Pixelate);
    engine.setBlurIntensity(10);
    engine.beginDraw(QPoint(3, 5));
    engine.endDraw(QPoint(90, 70));
    const QImage rendered = renderEngine(engine, gradientSnapshot());
    QCOMPARE(rendered.pixelColor(35, 35), whole.pixelColor(35, 35));
}

void AnnotationEngineTests::smoothBlurKeepsFlatColoursAndSoftensEdges()
{
    QImage flat(40, 40, QImage::Format_ARGB32_Premultiplied);
    flat.fill(QColor(30, 120, 200));
    QCOMPARE(ImageEffects::smoothBlur(flat, 5).pixelColor(20, 20), QColor(30, 120, 200));
    QCOMPARE(ImageEffects::smoothBlur(flat, 20).pixelColor(0, 0), QColor(30, 120, 200));

    QImage edge(40, 10, QImage::Format_ARGB32_Premultiplied);
    edge.fill(Qt::black);
    for (int y = 0; y < 10; ++y)
        for (int x = 20; x < 40; ++x)
            edge.setPixelColor(x, y, Qt::white);
    const QImage blurred = ImageEffects::smoothBlur(edge, 4);
    const int middle = blurred.pixelColor(20, 5).red();
    QVERIFY(middle > 60 && middle < 200);
    QVERIFY(blurred.pixelColor(17, 5).red() < middle);
    QVERIFY(blurred.pixelColor(23, 5).red() > middle);
    QCOMPARE(blurred.pixelColor(0, 5), QColor(Qt::black));
}

void AnnotationEngineTests::blurAndPixelateAreDifferentTools()
{
    const QPixmap snapshot = gradientSnapshot();
    AnnotationEngine blur;
    blur.setScreenSnapshot(snapshot);
    blur.setBlurIntensity(16);
    drawBlur(blur, QRect(20, 20, 120, 120));

    AnnotationEngine pixelate;
    pixelate.setScreenSnapshot(snapshot);
    pixelate.setBlurIntensity(16);
    pixelate.setCurrentTool(AnnotationEngine::Pixelate);
    pixelate.beginDraw(QPoint(20, 20));
    pixelate.endDraw(QPoint(139, 139));

    const QImage blurred = renderEngine(blur, snapshot);
    const QImage pixelated = renderEngine(pixelate, snapshot);
    QVERIFY(blurred != pixelated);
    // Pixelate paints flat blocks; the smooth blur changes from pixel to pixel.
    QCOMPARE(pixelated.pixelColor(33, 33), pixelated.pixelColor(34, 33));
    QVERIFY(blurred.pixelColor(33, 80) != blurred.pixelColor(38, 80));
    // Outside the region nothing changes.
    QCOMPARE(blurred.pixelColor(5, 5), snapshot.toImage().pixelColor(5, 5));
}

void AnnotationEngineTests::editingTextIsOneUndoStep()
{
    AnnotationEngine engine;
    engine.addTextAnnotation(QPoint(20, 20), QStringLiteral("before"));
    AnnotationEngine::TextStyle style = engine.textStyleOf(0);
    style.color = Qt::green;
    style.bold = false;
    QVERIFY(engine.updateTextAnnotation(0, QStringLiteral("after"), style));
    QCOMPARE(engine.textOf(0), QStringLiteral("after"));
    QCOMPARE(engine.textStyleOf(0).color, QColor(Qt::green));
    QVERIFY(!engine.textStyleOf(0).bold);

    engine.undo();
    QCOMPARE(engine.textOf(0), QStringLiteral("before"));
    QVERIFY(engine.textStyleOf(0).bold);
    engine.redo();
    QCOMPARE(engine.textOf(0), QStringLiteral("after"));
    // An unchanged edit adds no history entry.
    QVERIFY(!engine.updateTextAnnotation(0, QStringLiteral("after"), engine.textStyleOf(0)));
}

void AnnotationEngineTests::emptyingTextRemovesIt()
{
    AnnotationEngine engine;
    engine.addTextAnnotation(QPoint(20, 20), QStringLiteral("gone"));
    QVERIFY(engine.updateTextAnnotation(0, QString(), engine.textStyleOf(0)));
    QVERIFY(!engine.hasAnnotations());
    engine.undo();
    QCOMPARE(engine.textOf(0), QStringLiteral("gone"));
}

void AnnotationEngineTests::recolouringAndDeletingCanBeUndone()
{
    AnnotationEngine engine;
    engine.setColor(Qt::red);
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.beginDraw(QPoint(10, 10));
    engine.endDraw(QPoint(60, 60));
    engine.setSelectedIndex(0);

    QVERIFY(engine.setAnnotationColor(0, Qt::blue));
    QVERIFY(!engine.setAnnotationColor(0, Qt::blue));
    QVERIFY(engine.removeAnnotation(0));
    QVERIFY(!engine.hasAnnotations());
    QCOMPARE(engine.selectedIndex(), -1);

    engine.undo();
    QVERIFY(engine.hasAnnotations());
    engine.undo();
    // Back to red: rendering the rectangle edge shows the original colour.
    QPixmap canvas(80, 80);
    canvas.fill(Qt::white);
    const QImage image = renderEngine(engine, canvas);
    QCOMPARE(image.pixelColor(35, 10).red(), 255);
    QVERIFY(image.pixelColor(35, 10).blue() < 100);

    // Blur regions have no colour to change.
    engine.setCurrentTool(AnnotationEngine::Blur);
    engine.beginDraw(QPoint(0, 0));
    engine.endDraw(QPoint(20, 20));
    QVERIFY(!engine.setAnnotationColor(1, Qt::green));
}

void AnnotationEngineTests::textStyleIsStoredPerLabel()
{
    AnnotationEngine engine;
    engine.setTextBold(false);
    engine.setTextBackground(AnnotationEngine::TextOutline);
    engine.addTextAnnotation(QPoint(10, 10), QStringLiteral("one"));
    engine.setTextBold(true);
    engine.setTextBackground(AnnotationEngine::TextPlain);
    engine.addTextAnnotation(QPoint(10, 60), QStringLiteral("two"));

    QVERIFY(!engine.textStyleOf(0).bold);
    QCOMPARE(engine.textStyleOf(0).background, AnnotationEngine::TextOutline);
    QVERIFY(engine.textStyleOf(1).bold);
    QCOMPARE(engine.textStyleOf(1).background, AnnotationEngine::TextPlain);

    // A label being edited in place is not drawn twice.
    QPixmap canvas(200, 120);
    canvas.fill(Qt::white);
    const QImage visible = renderEngine(engine, canvas);
    engine.setHiddenIndex(0);
    const QImage hidden = renderEngine(engine, canvas);
    QVERIFY(visible != hidden);
    engine.setHiddenIndex(-1);
}

namespace {
void placeCounter(AnnotationEngine &engine, const QPoint &press, const QPoint &release)
{
    engine.setCurrentTool(AnnotationEngine::Counter);
    engine.beginDraw(press);
    engine.continueDraw(release);
    engine.endDraw(release);
}
}

void AnnotationEngineTests::countersNumberFromTheStartValue()
{
    AnnotationEngine engine;
    engine.setCounterStartValue(5);
    placeCounter(engine, QPoint(20, 20), QPoint(20, 20));
    engine.addCounterAnnotation(QPoint(60, 20));
    QCOMPARE(engine.counterValueOf(0), 5);
    QCOMPARE(engine.counterValueOf(1), 6);

    // Clearing for a new capture keeps the start value.
    engine.clear();
    placeCounter(engine, QPoint(20, 20), QPoint(20, 20));
    QCOMPARE(engine.counterValueOf(0), 5);

    engine.setCounterStartValue(0);
    QCOMPARE(engine.counterStartValue(), 1);
    engine.setCounterStartValue(5000);
    QCOMPARE(engine.counterStartValue(), 999);
}

void AnnotationEngineTests::counterNumberingStaysConsistentAfterUndoAndErase()
{
    AnnotationEngine engine;
    engine.setCounterStartValue(3);
    placeCounter(engine, QPoint(20, 20), QPoint(20, 20));
    placeCounter(engine, QPoint(80, 20), QPoint(80, 20));
    placeCounter(engine, QPoint(140, 20), QPoint(140, 20));
    QCOMPARE(engine.nextCounterValue(), 6);

    engine.undo();
    QCOMPARE(engine.nextCounterValue(), 5);
    engine.redo();
    QCOMPARE(engine.nextCounterValue(), 6);

    engine.setCurrentTool(AnnotationEngine::Eraser);
    QVERIFY(engine.eraseAnnotationAt(QPoint(140, 20)));
    QCOMPARE(engine.nextCounterValue(), 5);
    QVERIFY(engine.eraseAnnotationAt(QPoint(80, 20)));
    QVERIFY(engine.eraseAnnotationAt(QPoint(20, 20)));
    QCOMPARE(engine.nextCounterValue(), 3);
}

void AnnotationEngineTests::counterClickHasNoPointer()
{
    AnnotationEngine engine;
    engine.setCounterDragDistance(10);
    placeCounter(engine, QPoint(50, 50), QPoint(53, 52));
    QCOMPARE(engine.boundingRectOf(0), QRect(36, 36, 28, 28));
    QCOMPARE(engine.findAnnotationAt(QPoint(120, 50)), -1);
}

void AnnotationEngineTests::counterDragAddsAPointerThatIsPartOfTheCounter()
{
    AnnotationEngine engine;
    engine.setCounterDragDistance(10);
    engine.setPenWidth(3);
    placeCounter(engine, QPoint(50, 50), QPoint(150, 50));
    QCOMPARE(engine.counterValueOf(0), 1);

    const QRect bounds = engine.boundingRectOf(0);
    QCOMPARE(bounds.left(), 36);
    QVERIFY(bounds.right() >= 150);
    QCOMPARE(engine.findAnnotationAt(QPoint(110, 50)), 0);
    QCOMPARE(engine.findAnnotationAt(QPoint(148, 52)), 0);
    QCOMPARE(engine.findAnnotationAt(QPoint(110, 90)), -1);

    // Erasing the pointer erases the whole counter, and undo brings both back.
    engine.setCurrentTool(AnnotationEngine::Eraser);
    QVERIFY(engine.eraseAnnotationAt(QPoint(110, 50)));
    QVERIFY(!engine.hasAnnotations());
    engine.undo();
    QCOMPARE(engine.boundingRectOf(0), bounds);
}

void AnnotationEngineTests::counterPointerMovesAndUndoesWithTheCounter()
{
    AnnotationEngine engine;
    engine.setCounterDragDistance(10);
    placeCounter(engine, QPoint(50, 50), QPoint(50, 150));
    const QRect original = engine.boundingRectOf(0);

    engine.beginMove(0);
    engine.moveAnnotation(0, QPoint(30, 10));
    engine.endMove();
    QCOMPARE(engine.boundingRectOf(0), original.translated(30, 10));
    QCOMPARE(engine.findAnnotationAt(QPoint(80, 140)), 0);

    engine.undo();
    QCOMPARE(engine.boundingRectOf(0), original);
    engine.undo();
    QVERIFY(!engine.hasAnnotations());
    engine.redo();
    QCOMPARE(engine.boundingRectOf(0), original);
}

void AnnotationEngineTests::counterPointerRendersInTheExportedImage()
{
    AnnotationEngine engine;
    engine.setColor(Qt::blue);
    engine.setPenWidth(4);
    engine.setCounterDragDistance(10);
    placeCounter(engine, QPoint(60, 60), QPoint(160, 60));

    QPixmap canvas(200, 120);
    canvas.fill(Qt::white);
    const QImage screen = renderEngine(engine, canvas);
    QCOMPARE(screen.pixelColor(110, 60), QColor(Qt::blue));
    QCOMPARE(screen.pixelColor(110, 90), QColor(Qt::white));

    // The export crops the selection and renders with a negative offset.
    QPixmap crop(150, 80);
    crop.fill(Qt::white);
    const QImage exported = renderEngine(engine, crop, QPoint(-40, -30));
    QCOMPARE(exported.pixelColor(70, 30), QColor(Qt::blue));
    QCOMPARE(exported, screen.copy(40, 30, 150, 80));
}

void AnnotationEngineTests::arrowShaftStaysBehindTheTip_data()
{
    QTest::addColumn<AnnotationEngine::Tool>("tool");
    QTest::addColumn<int>("width");
    QTest::addColumn<int>("length");
    QTest::newRow("thin") << AnnotationEngine::Arrow << 3 << 120;
    QTest::newRow("thick") << AnnotationEngine::Arrow << 20 << 120;
    QTest::newRow("counter") << AnnotationEngine::Counter << 8 << 120;
    // Less space than the head needs, including a pointer just outside its circle.
    QTest::newRow("short") << AnnotationEngine::Arrow << 20 << 6;
    QTest::newRow("short-counter") << AnnotationEngine::Counter << 20 << 20;
}

void AnnotationEngineTests::arrowShaftStaysBehindTheTip()
{
    QFETCH(AnnotationEngine::Tool, tool);
    QFETCH(int, width);
    QFETCH(int, length);
    AnnotationEngine engine;
    engine.setCurrentTool(tool);
    engine.setColor(Qt::red);
    engine.setPenWidth(width);
    engine.setCounterDiameter(28);
    const QPoint tip(160, 60);
    engine.beginDraw(tip - QPoint(length, 0));
    engine.continueDraw(tip);

    QPixmap canvas(200, 120);
    canvas.fill(Qt::white);
    const auto checkTip = [](const QImage &image, const QPoint &end) {
        QCOMPARE(image.pixelColor(end - QPoint(3, 0)), QColor(Qt::red));
        QCOMPARE(image.pixelColor(end), QColor(Qt::white));
        // A flat cap at the tip would still stick out sideways.
        QCOMPARE(image.pixelColor(end + QPoint(-1, 2)), QColor(Qt::white));
    };
    checkTip(renderEngine(engine, canvas), tip);
    engine.endDraw(tip);
    const QPoint offset(-12, -8);
    const QImage exported = renderEngine(engine, canvas, offset);
    checkTip(exported, tip + offset);
    if (length == 120)
        QCOMPARE(exported.pixelColor(tip + offset - QPoint(90, 0)), QColor(Qt::red));
}

void AnnotationEngineTests::counterSizeIsStoredPerCounter()
{
    AnnotationEngine engine;
    engine.setCounterDiameter(40);
    placeCounter(engine, QPoint(50, 50), QPoint(50, 50));
    engine.setCounterDiameter(20);
    placeCounter(engine, QPoint(150, 50), QPoint(150, 50));

    QCOMPARE(engine.boundingRectOf(0), QRect(30, 30, 40, 40));
    QCOMPARE(engine.boundingRectOf(1), QRect(140, 40, 20, 20));
    engine.setCounterDiameter(1);
    QCOMPARE(engine.counterDiameter(), 16);
}

void AnnotationEngineTests::thickArrowWingsCanBeSelectedAndErased()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Arrow);
    engine.setPenWidth(20);
    engine.beginDraw({40, 60});
    engine.endDraw({160, 60});
    QCOMPARE(engine.findAnnotationAt({100, 90}), 0);
    QCOMPARE(engine.findAnnotationAt({100, 100}), -1);
    engine.rotateAnnotation(0, 90);
    QCOMPARE(engine.findAnnotationAt({70, 60}), 0);
    QVERIFY(engine.eraseAnnotationAt({130, 60}));
}

void AnnotationEngineTests::strokeBoundsFollowDrawingAndMovement()
{
    for (auto tool : {AnnotationEngine::Pen, AnnotationEngine::Highlighter}) {
        AnnotationEngine engine;
        engine.setCurrentTool(tool);
        engine.beginDraw({20, 50});
        const QRect initial = engine.currentPaintedBounds();
        engine.continueDraw({4, 85});
        QCOMPARE(engine.currentPaintedBounds(), initial.adjusted(-16, 0, 0, 35));
        engine.setShiftHeld(true);
        engine.continueDraw({80, 50});
        const QRect bounds = tool == AnnotationEngine::Pen
            ? initial.adjusted(0, 0, 60, 0) : initial.adjusted(-16, 0, 60, 35);
        QCOMPARE(engine.currentPaintedBounds(), bounds);
        engine.setShiftHeld(false);
        engine.endDraw({85, 40});
        const QRect finalBounds = bounds.adjusted(0, -10, 5, 0);
        QCOMPARE(engine.paintedBoundsOf(0), finalBounds);
        engine.moveAnnotation(0, {2, -1});
        engine.endMove();
        QCOMPARE(engine.paintedBoundsOf(0), finalBounds.translated(2, -1));
        engine.undo();
        QCOMPARE(engine.paintedBoundsOf(0), finalBounds);
        const int copy = engine.duplicateAnnotation(0, {-3, 6});
        QCOMPARE(engine.paintedBoundsOf(copy), finalBounds.translated(-3, 6));
    }
}

void AnnotationEngineTests::quickSettingsReflectOnlyTheSelectedObject()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Line);
    engine.beginDraw({20, 10});
    engine.endDraw({50, 60});
    engine.setCurrentTool(AnnotationEngine::Pixelate);
    engine.beginDraw({40, 30});
    engine.endDraw({70, 50});
    engine.setPenWidth(7);
    engine.setBlurIntensity(30);
    engine.setSelectedIndex(0);
    QCOMPARE(engine.selectedPenWidth(), 3);
    QCOMPARE(engine.selectedBlurIntensity(), 0);
    QVERIFY(engine.setAnnotationPenWidth(0, 11));
    QCOMPARE(engine.selectedPenWidth(), 11);
    QCOMPARE(engine.penWidth(), 7);
    engine.undo();
    QCOMPARE(engine.selectedPenWidth(), 3);
    engine.setSelectedIndex(1);
    QCOMPARE(engine.selectedPenWidth(), 0);
    QCOMPARE(engine.selectedBlurIntensity(), 16);
    QVERIFY(engine.setAnnotationBlurIntensity(1, 22));
    QCOMPARE(engine.selectedBlurIntensity(), 22);
    QCOMPARE(engine.blurIntensity(), 30);
    engine.setSelectedIndex(-1);
    QCOMPARE(engine.selectedPenWidth(), 0);
    QCOMPARE(engine.selectedBlurIntensity(), 0);
}

void AnnotationEngineTests::duplicateStaysInsideTheSelection()
{
    const QRect selection(20, 30, 240, 190);
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.beginDraw({250, 210});
    engine.endDraw({258, 218});
    const int corner = engine.duplicateInSelection(0, selection);
    QCOMPARE(engine.boundingRectOf(corner), engine.boundingRectOf(0).translated(-16, -16));

    engine.beginDraw({50, 198});
    engine.endDraw({74, 210});
    engine.rotateAnnotation(2, 45);
    const int rotated = engine.duplicateInSelection(2, selection);
    QCOMPARE(engine.boundingRectOf(rotated), engine.boundingRectOf(2).translated(16, -16));
    QVERIFY(selection.contains(engine.boundingRectOf(rotated)));

    const QRect tiny(248, 208, 12, 12);
    const int copy = engine.duplicateInSelection(0, tiny);
    QVERIFY(tiny.contains(engine.boundingRectOf(copy)));
}

QTEST_MAIN(AnnotationEngineTests)

void AnnotationEngineTests::shiftSnapsLinesAndArrowsTo45Degrees()
{
    using H = AnnotationEngine::ShapeHandle;
    AnnotationEngine engine;
    engine.setShiftHeld(true);
    engine.setCurrentTool(AnnotationEngine::Line);
    engine.beginDraw(QPoint(0, 0));
    engine.endDraw(QPoint(100, 8));
    QVERIFY(near(handlePosition(engine, 0, H::End), QPointF(100, 0)));

    engine.setCurrentTool(AnnotationEngine::Arrow);
    engine.beginDraw(QPoint(0, 0));
    engine.continueDraw(QPoint(30, 20));
    engine.endDraw(QPoint(50, 48));
    const QPointF end = handlePosition(engine, 1, H::End);
    QVERIFY(qAbs(end.x() - end.y()) <= 1.0);
}

void AnnotationEngineTests::shiftTurnsAPenStrokeIntoAStraightLine()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Pen);
    engine.setShiftHeld(true);
    engine.beginDraw(QPoint(10, 10));
    engine.continueDraw(QPoint(40, 14));
    engine.continueDraw(QPoint(70, 6));
    engine.endDraw(QPoint(90, 13));

    QCOMPARE(engine.rotatedBoundingRectOf(0), QRectF(10, 10, 81, 1));
}

void AnnotationEngineTests::altDrawsBoxesFromTheirCenter()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.setAltHeld(true);
    engine.beginDraw(QPoint(50, 50));
    engine.endDraw(QPoint(70, 60));
    QCOMPARE(engine.rotatedBoundingRectOf(0), QRectF(30, 40, 41, 21));

    // Shift and Alt together: a square around the press point.
    engine.setCurrentTool(AnnotationEngine::Circle);
    engine.setShiftHeld(true);
    engine.beginDraw(QPoint(100, 100));
    engine.endDraw(QPoint(130, 110));
    QCOMPARE(engine.rotatedBoundingRectOf(1), QRectF(90, 90, 21, 21));
}

void AnnotationEngineTests::resizingABoxKeepsTheOppositeCornerAndUndoes()
{
    using H = AnnotationEngine::ShapeHandle;
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.beginDraw(QPoint(10, 10));
    engine.endDraw(QPoint(50, 30));
    QCOMPARE(engine.shapeHandlesOf(0).size(), 6); // 20 px tall: no left/right edge handles

    engine.beginShapeResize(0, H::BottomRight);
    engine.resizeShape(QPointF(80, 60), false);
    engine.endShapeResize();
    QCOMPARE(engine.rotatedBoundingRectOf(0), QRectF(10, 10, 71, 51));

    engine.beginShapeResize(0, H::Top);
    engine.resizeShape(QPointF(999, 0), false);
    engine.endShapeResize();
    QCOMPARE(engine.rotatedBoundingRectOf(0), QRectF(10, 0, 71, 61));

    engine.undo();
    engine.undo();
    QCOMPARE(engine.rotatedBoundingRectOf(0), QRectF(10, 10, 41, 21));
    engine.redo();
    QCOMPARE(engine.rotatedBoundingRectOf(0), QRectF(10, 10, 71, 51));

    // Shift on a corner keeps the proportions.
    engine.beginShapeResize(0, H::BottomRight);
    engine.resizeShape(QPointF(150, 70), true);
    engine.endShapeResize();
    const QRectF ratio = engine.rotatedBoundingRectOf(0);
    QVERIFY(qAbs(ratio.width() / ratio.height() - 71.0 / 51.0) < 0.05);
}

void AnnotationEngineTests::resizingARotatedBoxKeepsTheOppositeCornerOnScreen()
{
    using H = AnnotationEngine::ShapeHandle;
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.beginDraw(QPoint(100, 100));
    engine.endDraw(QPoint(160, 140));
    engine.rotateAnnotation(0, 30.0);

    const QPointF fixedCorner = handlePosition(engine, 0, H::TopLeft);
    const QPointF dragged = handlePosition(engine, 0, H::BottomRight);
    engine.beginShapeResize(0, H::BottomRight);
    engine.resizeShape(dragged + QPointF(25, 15), false);
    engine.endShapeResize();

    QVERIFY(near(handlePosition(engine, 0, H::TopLeft), fixedCorner, 1.5));
    QVERIFY(near(handlePosition(engine, 0, H::BottomRight), dragged + QPointF(25, 15), 1.5));
    QCOMPARE(engine.rotationDegreesOf(0), 30.0);
}

void AnnotationEngineTests::lineEndsFollowTheMouseAlsoWhenRotated()
{
    using H = AnnotationEngine::ShapeHandle;
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Line);
    engine.beginDraw(QPoint(0, 0));
    engine.endDraw(QPoint(40, 0));
    engine.rotateAnnotation(0, 90.0);
    QVERIFY(near(handlePosition(engine, 0, H::Start), QPointF(20, -20)));
    QVERIFY(near(handlePosition(engine, 0, H::End), QPointF(20, 20)));

    engine.beginShapeResize(0, H::End);
    engine.resizeShape(QPointF(60, 20), false);
    engine.endShapeResize();
    QVERIFY(near(handlePosition(engine, 0, H::Start), QPointF(20, -20)));
    QVERIFY(near(handlePosition(engine, 0, H::End), QPointF(60, 20)));

    engine.undo();
    QVERIFY(near(handlePosition(engine, 0, H::End), QPointF(20, 20)));
    QCOMPARE(engine.rotationDegreesOf(0), 90.0);
}

void AnnotationEngineTests::counterPointerTipCanBeDragged()
{
    using H = AnnotationEngine::ShapeHandle;
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Counter);
    engine.beginDraw(QPoint(50, 50));
    engine.endDraw(QPoint(50, 50));
    QVERIFY(engine.shapeHandlesOf(0).isEmpty()); // no pointer, nothing to drag

    engine.beginDraw(QPoint(100, 100));
    engine.endDraw(QPoint(180, 100));
    engine.beginShapeResize(1, H::End);
    engine.resizeShape(QPointF(100, 190), false);
    engine.endShapeResize();
    QVERIFY(near(handlePosition(engine, 1, H::End), QPointF(100, 190)));
}

void AnnotationEngineTests::propertyEditsFoldIntoOneUndoStepPerDrag()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.beginDraw(QPoint(10, 10));
    engine.endDraw(QPoint(50, 50));
    const QRectF thin = engine.rotatedBoundingRectOf(0);

    QVERIFY(engine.setAnnotationPenWidth(0, 5));
    QVERIFY(engine.setAnnotationPenWidth(0, 8));
    engine.finishPropertyEdit();
    QVERIFY(engine.setAnnotationPenWidth(0, 12));
    engine.undo();
    engine.undo();
    QVERIFY(engine.canUndo()); // only the drawing is left
    engine.undo();
    QVERIFY(!engine.canUndo());
    engine.redo();
    QCOMPARE(engine.rotatedBoundingRectOf(0), thin);

    QVERIFY(!engine.setAnnotationBlurIntensity(0, 30)); // not a blur
    engine.setCurrentTool(AnnotationEngine::Blur);
    engine.beginDraw(QPoint(60, 60));
    engine.endDraw(QPoint(90, 90));
    QVERIFY(engine.setAnnotationBlurIntensity(1, 30));
    QVERIFY(!engine.setAnnotationPenWidth(1, 9)); // blur has no outline
}

void AnnotationEngineTests::filledShapesAreHitInside()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.beginDraw(QPoint(10, 10));
    engine.endDraw(QPoint(110, 110));
    QCOMPARE(engine.findAnnotationAt(QPoint(60, 60)), -1);
    QVERIFY(!engine.isFilled(0));

    QVERIFY(engine.setAnnotationFilled(0, true));
    QVERIFY(engine.isFilled(0));
    QCOMPARE(engine.findAnnotationAt(QPoint(60, 60)), 0);

    engine.setShapeFill(true);
    engine.setCurrentTool(AnnotationEngine::Circle);
    engine.beginDraw(QPoint(200, 200));
    engine.endDraw(QPoint(300, 300));
    QCOMPARE(engine.findAnnotationAt(QPoint(250, 250)), 1);

    engine.setCurrentTool(AnnotationEngine::Line);
    engine.beginDraw(QPoint(0, 400));
    engine.endDraw(QPoint(100, 400));
    QVERIFY(!engine.setAnnotationFilled(2, false)); // lines cannot be filled
}

void AnnotationEngineTests::duplicatesAreShiftedAndContinueCounterNumbers()
{
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.beginDraw(QPoint(10, 10));
    engine.endDraw(QPoint(50, 30));
    QCOMPARE(engine.duplicateAnnotation(0, QPoint(12, 12)), 1);
    QCOMPARE(engine.rotatedBoundingRectOf(1), QRectF(22, 22, 41, 21));

    engine.setCurrentTool(AnnotationEngine::Counter);
    engine.beginDraw(QPoint(200, 200));
    engine.endDraw(QPoint(200, 200));
    const int copy = engine.duplicateAnnotation(2, QPoint(12, 12));
    QCOMPARE(engine.counterValueOf(copy), engine.counterValueOf(2) + 1);

    engine.undo();
    QCOMPARE(engine.duplicateAnnotation(99, QPoint(1, 1)), -1);
    QCOMPARE(engine.nextCounterValue(), engine.counterValueOf(2) + 1);
}

void AnnotationEngineTests::labelBeingEditedFollowsRemovalsAndUndo()
{
    AnnotationEngine engine;
    engine.addTextAnnotation(QPoint(10, 10), QStringLiteral("A"));
    engine.addTextAnnotation(QPoint(10, 100), QStringLiteral("B"));
    engine.addTextAnnotation(QPoint(10, 200), QStringLiteral("C"));
    engine.setHiddenIndex(1); // B is open in the editor

    QVERIFY(engine.eraseAnnotationAt(QPoint(14, 14)));
    QCOMPARE(engine.hiddenIndex(), 0);
    QCOMPARE(engine.textOf(engine.hiddenIndex()), QStringLiteral("B"));
    engine.undo();
    QCOMPARE(engine.textOf(engine.hiddenIndex()), QStringLiteral("B"));
    engine.redo();
    QCOMPARE(engine.textOf(engine.hiddenIndex()), QStringLiteral("B"));

    QVERIFY(engine.removeAnnotation(1)); // C, after B
    QCOMPARE(engine.textOf(engine.hiddenIndex()), QStringLiteral("B"));
    QVERIFY(engine.removeAnnotation(engine.hiddenIndex()));
    QCOMPARE(engine.hiddenIndex(), -1);
}

void AnnotationEngineTests::boxesDraggedUpOrLeftKeepTheirSize()
{
    AnnotationEngine engine;
    for (AnnotationEngine::Tool tool : {AnnotationEngine::Rectangle, AnnotationEngine::Circle,
                                        AnnotationEngine::SemiRect, AnnotationEngine::Blur}) {
        engine.setCurrentTool(tool);
        engine.beginDraw(QPoint(50, 30));
        engine.endDraw(QPoint(10, 10));
        QCOMPARE(engine.rotatedBoundingRectOf(engine.annotationCount() - 1), QRectF(10, 10, 41, 21));
    }
    // The edge of a box dragged up-left is hit where it is drawn.
    QCOMPARE(engine.findAnnotationAt(QPoint(10, 20)), engine.annotationCount() - 1);
}

void AnnotationEngineTests::undoDuringAShapeResizeEndsTheGesture()
{
    using H = AnnotationEngine::ShapeHandle;
    AnnotationEngine engine;
    engine.setCurrentTool(AnnotationEngine::Rectangle);
    engine.beginDraw(QPoint(10, 10));
    engine.endDraw(QPoint(50, 50));
    engine.beginDraw(QPoint(100, 100));
    engine.endDraw(QPoint(140, 140));
    const QRectF first = engine.rotatedBoundingRectOf(0);
    const QRectF second = engine.rotatedBoundingRectOf(1);

    QVERIFY(engine.eraseAnnotationAt(QPoint(10, 30)));
    engine.beginShapeResize(0, H::BottomRight);
    engine.resizeShape(QPointF(200, 200), false);

    // Ctrl+Z mid-drag takes the drag back; later moves of the held handle
    // change nothing, also after the next undo brings the first box back.
    engine.undo();
    QCOMPARE(engine.rotatedBoundingRectOf(0), second);
    engine.resizeShape(QPointF(300, 300), false);
    QCOMPARE(engine.rotatedBoundingRectOf(0), second);
    engine.undo();
    engine.resizeShape(QPointF(300, 300), false);
    engine.endShapeResize();
    QCOMPARE(engine.rotatedBoundingRectOf(0), first);
    QCOMPARE(engine.rotatedBoundingRectOf(1), second);
}

#include "AnnotationEngineTests.moc"

void AnnotationEngineTests::paintedBoundsCoverEverythingAnAnnotationDraws()
{
    // Partial repaints rely on these bounds; nothing may be drawn outside.
    struct Case { AnnotationEngine::Tool tool; int penWidth; QPoint from; QPoint to; qreal rotation; };
    const QList<Case> cases = {
        {AnnotationEngine::Pen, 20, QPoint(100, 100), QPoint(200, 140), 0.0},
        {AnnotationEngine::Highlighter, 20, QPoint(100, 150), QPoint(260, 150), 0.0},
        {AnnotationEngine::Arrow, 1, QPoint(100, 100), QPoint(220, 160), 0.0},
        {AnnotationEngine::Arrow, 20, QPoint(100, 100), QPoint(220, 160), 0.0},
        {AnnotationEngine::Line, 20, QPoint(100, 100), QPoint(220, 100), 0.0},
        {AnnotationEngine::Rectangle, 20, QPoint(100, 100), QPoint(220, 160), 30.0},
        {AnnotationEngine::Circle, 20, QPoint(100, 100), QPoint(220, 160), 0.0},
        {AnnotationEngine::Counter, 20, QPoint(150, 150), QPoint(260, 220), 0.0},
    };
    const auto drawsOnlyInside = [](AnnotationEngine &engine, const QRect &bounds) {
        QPixmap canvas(420, 420);
        canvas.fill(Qt::white);
        const QImage image = renderEngine(engine, canvas);
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (image.pixel(x, y) != qRgb(255, 255, 255) && !bounds.contains(x, y))
                    return false;
            }
        }
        return true;
    };
    for (const Case &c : cases) {
        AnnotationEngine engine;
        engine.setColor(Qt::red);
        engine.setPenWidth(c.penWidth);
        engine.setCurrentTool(c.tool);
        engine.beginDraw(c.from);
        engine.continueDraw((c.from + c.to) / 2 + QPoint(0, 20));
        engine.continueDraw(c.to);
        QVERIFY2(drawsOnlyInside(engine, engine.currentPaintedBounds()), qPrintable(QString::number(c.tool)));
        engine.endDraw(c.to);
        QVERIFY(engine.currentPaintedBounds().isEmpty());
        if (!qFuzzyIsNull(c.rotation))
            engine.rotateAnnotation(0, c.rotation);
        QVERIFY(!engine.paintedBoundsOf(0).isEmpty());
        QVERIFY2(drawsOnlyInside(engine, engine.paintedBoundsOf(0)), qPrintable(QString::number(c.tool)));
    }
}

void AnnotationEngineTests::textBoundsFollowEditsOfTheLabel()
{
    // Laid-out labels are cached, so edits must still change the bounds.
    AnnotationEngine engine;
    engine.addTextAnnotation(QPoint(20, 20), QStringLiteral("ab"));
    const QRect shortBounds = engine.boundingRectOf(0);
    AnnotationEngine::TextStyle style = engine.textStyleOf(0);
    QVERIFY(engine.updateTextAnnotation(0, QStringLiteral("ab and a lot more"), style));
    QVERIFY(engine.boundingRectOf(0).width() > shortBounds.width());
    style.fontSize = 48;
    QVERIFY(engine.updateTextAnnotation(0, QStringLiteral("ab"), style));
    QVERIFY(engine.boundingRectOf(0).height() > shortBounds.height());
    engine.undo();
    engine.undo();
    QCOMPARE(engine.boundingRectOf(0), shortBounds);
}
