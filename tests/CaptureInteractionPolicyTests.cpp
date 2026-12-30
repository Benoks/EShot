#include <QtTest>
#include <QSettings>
#include "capture/CaptureInteractionPolicy.h"
#include "core/TranslationManager.h"

class CaptureInteractionPolicyTests : public QObject {
    Q_OBJECT
private slots:
    void movingDuringDragPreservesSizeAndCornerOrder()
    {
        const QRect canvas(0, 0, 800, 600);
        for (const int dx : {-100, 100}) {
            for (const int dy : {-75, 75}) {
                SelectionDrag drag;
                QPoint start(250, 220);
                QPoint end = start;
                drag.update(start, end, start + QPoint(dx, dy), canvas);
                const QRect original = rectFromCorners(start, end);

                drag.moving = true;
                const QPoint shift(21, -12);
                drag.update(start, end, end + shift, canvas);
                QCOMPARE(rectFromCorners(start, end), original.translated(shift));
                QCOMPARE(start, QPoint(271, 208));
                QCOMPARE(end - start, QPoint(dx, dy));

                drag.moving = false;
                drag.update(start, end, end + QPoint(15, 5), canvas);
                QCOMPARE(start, QPoint(271, 208));
                QCOMPARE(end - start, QPoint(dx + 15, dy + 5));
            }
        }
    }

    void movementStopsAtEdgesWithoutAResizeOnRelease()
    {
        const QRect canvas(-250, -100, 700, 500);
        QPoint start(70, 80);
        QPoint end(10, 40);
        SelectionDrag drag;
        drag.moving = true;
        const QPoint pointer(440, 390);
        drag.update(start, end, pointer, canvas);
        QCOMPARE(start, canvas.bottomRight());
        QCOMPARE(end, QPoint(389, 359));

        drag.moving = false;
        drag.update(start, end, pointer, canvas);
        QCOMPARE(end, QPoint(389, 359));
        drag.update(start, end, pointer - QPoint(10, 10), canvas);
        QCOMPARE(end, QPoint(379, 349));

        drag.moving = true;
        drag.update(start, end, QPoint(-600, -600), canvas);
        QCOMPARE(end, canvas.topLeft());
        QCOMPARE(start - end, QPoint(70, 50));
    }

    void spaceRespectsCustomShortcuts()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings settings(dir.filePath("shortcuts.ini"), QSettings::IniFormat);
        QVERIFY(spaceMovesSelection(settings, Qt::NoModifier));
        QVERIFY(spaceMovesSelection(settings, Qt::ControlModifier));
        QVERIFY(!spaceMovesSelection(settings, Qt::AltModifier));
        QVERIFY(!spaceMovesSelection(settings, Qt::ShiftModifier));

        settings.setValue("overlayShortcut/actionCopy", "Ctrl+Space");
        QVERIFY(spaceMovesSelection(settings, Qt::NoModifier));
        QVERIFY(!spaceMovesSelection(settings, Qt::ControlModifier));
        settings.setValue("overlayShortcut/toolText", "Space");
        QVERIFY(!spaceMovesSelection(settings, Qt::NoModifier));
        settings.setValue("overlayShortcut/toolText", "");
        QVERIFY(spaceMovesSelection(settings, Qt::NoModifier));
        QCOMPARE(settings.group(), QString());
    }

    void resizeHandleReleasesActiveTool()
    {
        QVERIFY(shouldReleaseToolForResize(true, 3, 0));
        QVERIFY(!shouldReleaseToolForResize(false, 3, 0));
        QVERIFY(!shouldReleaseToolForResize(true, 0, 0));
    }

    void toolPersistenceDefaultsToNone()
    {
        QCOMPARE(initialAnnotationTool(false, 5, 0), 0);
        QCOMPARE(initialAnnotationTool(true, 5, 0), 5);
    }

    void captureHintsOnlyAppearBeforeInteraction()
    {
        QVERIFY(shouldShowCaptureHints(true, false, false, false));
        QVERIFY(!shouldShowCaptureHints(false, false, false, false));
        QVERIFY(!shouldShowCaptureHints(true, true, false, false));
        QVERIFY(!shouldShowCaptureHints(true, false, true, false));
        QVERIFY(!shouldShowCaptureHints(true, false, false, true));
    }

    void captureHintStaysCenteredInsideTheActiveMonitor()
    {
        QCOMPARE(captureHintRect(QRect(1920, 0, 1920, 1080), QSize(640, 76)),
                 QRect(2560, 24, 640, 76));
        QCOMPARE(captureHintRect(QRect(0, 0, 480, 320), QSize(640, 76)),
                 QRect(16, 24, 448, 76));
    }

    void quickSettingsTabFitsTranslatedTextAndScreen()
    {
        QCOMPARE(quickSettingsTabHeight(70, 1080), 118);
        QCOMPARE(quickSettingsTabHeight(136, 1080), 168);
        QCOMPARE(quickSettingsTabHeight(400, 300), 236);
    }

    void selectionButtonsFollowMovesBetweenOutputsInBothDirections()
    {
        const QRect left(0, 0, 1920, 1200);
        const QRect right(1920, 0, 1920, 1080);
        const QList<QRect> monitors = {left, right};
        QCOMPARE(selectionUiMonitorRect(QRect(2100, 200, 600, 400), monitors, left), right);
        QCOMPARE(selectionUiMonitorRect(QRect(200, 200, 600, 400), monitors, right), left);
        QCOMPARE(selectionUiMonitorRect(QRect(1700, 200, 600, 400), monitors, left), right);
        QCOMPARE(selectionUiMonitorRect(QRect(1500, 200, 600, 400), monitors, right), left);
    }

    void selectionButtonsUseOverlapWhenTheCentreFallsInADesktopGap()
    {
        const QRect left(-200, 0, 100, 100);
        const QRect right(100, 0, 100, 100);
        const QList<QRect> monitors = {left, right};
        QCOMPARE(selectionUiMonitorRect(QRect(-180, 20, 310, 40), monitors, right), left);
        QCOMPARE(selectionUiMonitorRect(QRect(-130, 20, 310, 40), monitors, left), right);
        QCOMPARE(selectionUiMonitorRect(QRect(-200, 20, 400, 40), monitors, right), right);
        QCOMPARE(selectionUiMonitorRect(QRect(), monitors, left), left);
    }

    void overlayInputTakesPriorityOverInlineTextEditing()
    {
        QCOMPARE(managedProxyKeyDestination(false, false),
                 ManagedProxyKeyDestination::CaptureOverlay);
        QCOMPARE(managedProxyKeyDestination(true, false),
                 ManagedProxyKeyDestination::TextEditor);
        QCOMPARE(managedProxyKeyDestination(false, true),
                 ManagedProxyKeyDestination::OverlayInput);
        QCOMPARE(managedProxyKeyDestination(true, true),
                 ManagedProxyKeyDestination::OverlayInput);
    }

    void managedProxyWindowIsAlsoACaptureKeySource()
    {
        QVERIFY(isManagedProxyInputSource(true, false));
        QVERIFY(isManagedProxyInputSource(false, true));
        QVERIFY(!isManagedProxyInputSource(false, false));
    }

    void overlayEditorIsResolvedFromItsScreenRect()
    {
        const QList<QRect> fields = {QRect(100, 100, 80, 32), QRect(100, 140, 80, 32)};
        QCOMPARE(overlayEditorIndexAt(fields, QPoint(130, 155)), 1);
        QCOMPARE(overlayEditorIndexAt(fields, QPoint(20, 20)), -1);
    }

    void singleClickSelectsTheOverlayEditorValue()
    {
        QVERIFY(shouldSelectOverlayEditorOnPointerPress(true));
        QVERIFY(!shouldSelectOverlayEditorOnPointerPress(false));
    }

    void completedScreenSelectionRestoresCaptureKeyboardFocus()
    {
        QVERIFY(shouldRestoreCaptureKeyboardFocus(true, true, false));
        QVERIFY(!shouldRestoreCaptureKeyboardFocus(false, true, false));
        QVERIFY(!shouldRestoreCaptureKeyboardFocus(true, false, false));
        QVERIFY(!shouldRestoreCaptureKeyboardFocus(true, true, true));
    }

    void managedProxyActivatesWhenOverlayAppears()
    {
        QVERIFY(shouldActivateManagedProxyOnPresent(true, false));
        QVERIFY(!shouldActivateManagedProxyOnPresent(false, false));
        QVERIFY(!shouldActivateManagedProxyOnPresent(true, true));
    }

    void captureActivationFallsBackToCompositorThenBanner()
    {
        using A = CaptureActivationAction;
        // Too early to judge.
        QCOMPARE(captureActivationAction(50, false, false, false, true), A::None);
        // Proxy refused: ask KWin once.
        QCOMPARE(captureActivationAction(CaptureActivationCheckMs, false, false, false, true),
                 A::RequestCompositorActivation);
        QCOMPARE(captureActivationAction(CaptureActivationCheckMs, false, false, true, true), A::None);
        // Not KDE: no compositor fallback.
        QCOMPARE(captureActivationAction(CaptureActivationCheckMs, false, false, false, false), A::None);
        // Still nothing after a second: show the banner.
        QCOMPARE(captureActivationAction(CaptureInputBannerMs, false, false, true, true),
                 A::ShowInputBlockedBanner);
        QCOMPARE(captureActivationAction(CaptureInputBannerMs, false, false, false, false),
                 A::ShowInputBlockedBanner);
        // EShot active or input already arrived: nothing to do.
        QCOMPARE(captureActivationAction(CaptureInputBannerMs, true, false, false, true), A::None);
        QCOMPARE(captureActivationAction(CaptureInputBannerMs, false, true, false, true), A::None);
        QCOMPARE(captureActivationAction(CaptureActivationCheckMs, true, false, false, true), A::None);
    }

    void windowTitleTokenIsFilledOrDroppedWithItsSeparator()
    {
        QCOMPARE(applyWindowTitleToken(QStringLiteral("Shot_%T_%Y"), QStringLiteral("Game")),
                 QStringLiteral("Shot_Game_%Y"));
        QCOMPARE(applyWindowTitleToken(QStringLiteral("Shot_%T_%Y"), QString()),
                 QStringLiteral("Shot_%Y"));
        QCOMPARE(applyWindowTitleToken(QStringLiteral("%T-%Y"), QString()), QStringLiteral("%Y"));
        QCOMPARE(applyWindowTitleToken(QStringLiteral("Shot %T"), QString()), QStringLiteral("Shot"));
        QCOMPARE(applyWindowTitleToken(QStringLiteral("%T"), QString()), QString());
        QCOMPARE(applyWindowTitleToken(QStringLiteral("A_%T_%T_B"), QString()), QStringLiteral("A_B"));
        QCOMPARE(applyWindowTitleToken(QStringLiteral("Shot_%Y"), QString()), QStringLiteral("Shot_%Y"));
    }

    void exclusiveFullscreenUsesDuplicationWithoutForeground()
    {
        const WindowsCapturePlan normal = windowsCapturePlan(false);
        QVERIFY(!normal.preferDuplication);
        QVERIFY(normal.takeForeground);
        const WindowsCapturePlan game = windowsCapturePlan(true);
        QVERIFY(game.preferDuplication);
        QVERIFY(!game.takeForeground);
    }

    void cornerResizeKeepsOppositeCornerFixed()
    {
        const QRect start(100, 200, 50, 40);
        const QSize grown(70, 60);
        QCOMPARE(cornerResizeTopLeft(start, grown, false, false), QPoint(100, 200));
        QCOMPARE(cornerResizeTopLeft(start, grown, true, true), QPoint(80, 180));
        QCOMPARE(cornerResizeTopLeft(start, grown, false, true), QPoint(100, 180));
        QCOMPARE(cornerResizeTopLeft(start, grown, true, false), QPoint(80, 200));
        const QSize shrunk(30, 20);
        QCOMPARE(cornerResizeTopLeft(start, shrunk, true, true), QPoint(120, 220));
    }

    void managedProxyGrabsKeyboardOnlyForCompletedCapture()
    {
        QVERIFY(shouldGrabCaptureKeyboardFromManagedProxy(true, true, true, false));
        QVERIFY(!shouldGrabCaptureKeyboardFromManagedProxy(false, true, true, false));
        QVERIFY(!shouldGrabCaptureKeyboardFromManagedProxy(true, false, true, false));
        QVERIFY(!shouldGrabCaptureKeyboardFromManagedProxy(true, true, false, false));
        QVERIFY(!shouldGrabCaptureKeyboardFromManagedProxy(true, true, true, true));
    }

    void xwaylandModalIsDetachedFromUnmanagedOverlay()
    {
        QVERIFY(shouldDetachModalFromOverlay(true));
        QVERIFY(!shouldDetachModalFromOverlay(false));
    }

    void partialOverlayUpdatesOnlyUseWholePixelScales()
    {
        QVERIFY(shouldUsePartialOverlayUpdates(1.0));
        QVERIFY(shouldUsePartialOverlayUpdates(2.0));
        QVERIFY(!shouldUsePartialOverlayUpdates(1.25));
        QVERIFY(!shouldUsePartialOverlayUpdates(1.5));
        QVERIFY(!shouldUsePartialOverlayUpdates(1.75));
        QVERIFY(!shouldUsePartialOverlayUpdates(0.0));
    }

    void disabledCrosshairDoesNotRepaintOnMove()
    {
        QVERIFY(shouldRepaintCrosshairOnMove(QStringLiteral("dash")));
        QVERIFY(shouldRepaintCrosshairOnMove(QStringLiteral("solid")));
        QVERIFY(!shouldRepaintCrosshairOnMove(QStringLiteral("none")));
    }

    void crosshairMovementOnlyInvalidatesThinLineRegions()
    {
        const QRect canvas(0, 0, 3840, 1080);
        const QRegion dirty = crosshairUpdateRegion(
            QPoint(200, 300), QPoint(240, 330), canvas);

        QVERIFY(dirty.contains(QPoint(200, 10)));
        QVERIFY(dirty.contains(QPoint(240, 1000)));
        QVERIFY(dirty.contains(QPoint(10, 300)));
        QVERIFY(dirty.contains(QPoint(3800, 330)));
        QVERIFY(!dirty.contains(QPoint(1000, 700)));
        QVERIFY(dirty.boundingRect() == canvas);

        qsizetype dirtyArea = 0;
        for (const QRect &rect : dirty)
            dirtyArea += static_cast<qsizetype>(rect.width()) * rect.height();
        QVERIFY(dirtyArea < static_cast<qsizetype>(canvas.width()) * canvas.height() / 50);
    }

    void selectionMovementOnlyInvalidatesChangedEdgesAndLabels()
    {
        const QRect canvas(0, 0, 3840, 1080);
        const QRect previous(100, 100, 800, 600);
        const QRect current(106, 104, 800, 600);
        const QRegion dirty = selectionUpdateRegion(previous, current, canvas);

        QVERIFY(dirty.contains(previous.topLeft()));
        QVERIFY(dirty.contains(current.bottomRight()));
        QVERIFY(dirty.contains(previous.bottomRight() + QPoint(6, 6)));
        QVERIFY(dirty.contains(previous.topLeft() - QPoint(6, 6)));
        QVERIFY(!dirty.contains(QPoint(500, 400)));

        qsizetype dirtyArea = 0;
        for (const QRect &rect : dirty)
            dirtyArea += static_cast<qsizetype>(rect.width()) * rect.height();
        QVERIFY(dirtyArea < static_cast<qsizetype>(canvas.width()) * canvas.height() / 20);
    }

    void selectionStartInvalidatesTheDismissedCaptureInfoPanel()
    {
        const QRect canvas(0, 0, 1920, 1080);
        const QRect selection(420, 260, 1, 1);
        const QRect infoPanel(640, 24, 640, 132);

        const QRegion dirty = selectionStartUpdateRegion(
            selection, canvas, infoPanel);

        QVERIFY(dirty.contains(infoPanel.topLeft()));
        QVERIFY(dirty.contains(infoPanel.bottomRight()));
        QVERIFY(dirty.contains(selection.topLeft()));
        QVERIFY(!dirty.contains(QPoint(100, 900)));
    }

    void edgeResizeHandlesAdjustOnlyTheirMatchingAxis()
    {
        const QRect selection(100, 200, 80, 60);

        QCOMPARE(selectionResizeHandleAt(selection, QPoint(140, 200)),
                 SelectionResizeHandle::Top);
        QCOMPARE(selectionResizeHandleAt(selection,
                                         QPoint(selection.center().x(), selection.top() + 14)),
                 SelectionResizeHandle::Top);
        QCOMPARE(selectionResizeHandleAt(selection, QPoint(179, 230)),
                 SelectionResizeHandle::Right);
        QCOMPARE(selectionResizeHandleAt(selection, QPoint(140, 259)),
                 SelectionResizeHandle::Bottom);
        QCOMPARE(selectionResizeHandleAt(selection, QPoint(100, 230)),
                 SelectionResizeHandle::Left);

        QCOMPARE(resizedSelectionForHandle(selection, SelectionResizeHandle::Top,
                                           QPoint(140, 180)),
                 QRect(100, 180, 80, 80));
        QCOMPARE(resizedSelectionForHandle(selection, SelectionResizeHandle::Right,
                                           QPoint(205, 230)),
                 QRect(100, 200, 106, 60));
        QCOMPARE(resizedSelectionForHandle(selection, SelectionResizeHandle::Bottom,
                                           QPoint(140, 280)),
                 QRect(100, 200, 80, 81));
        QCOMPARE(resizedSelectionForHandle(selection, SelectionResizeHandle::Left,
                                           QPoint(70, 230)),
                 QRect(70, 200, 110, 60));
        // Dragging an edge past the opposite one keeps the full span.
        QCOMPARE(resizedSelectionForHandle(selection, SelectionResizeHandle::Right,
                                           QPoint(60, 230)),
                 QRect(60, 200, 41, 60));
    }

    void selectionDraggedUpOrLeftKeepsItsSize()
    {
        QCOMPARE(rectFromCorners(QPoint(10, 20), QPoint(50, 60)), QRect(10, 20, 41, 41));
        QCOMPARE(rectFromCorners(QPoint(50, 60), QPoint(10, 20)), QRect(10, 20, 41, 41));
        QCOMPARE(rectFromCorners(QPoint(50, 20), QPoint(10, 60)), QRect(10, 20, 41, 41));
    }

    void selectionFrameSharesPixelAlignedHandleCentersAtFractionalScale()
    {
        const QRect selection(20, 10, 22, 20);
        const qreal scale = 1.25;
        const SelectionFrameSegments segments = selectionFrameSegments(selection, scale);

        QCOMPARE(segments.thickness, 0.8);
        QCOMPARE(selectionFrameHandleCenter(selection, SelectionResizeHandle::TopRight, scale).x(),
                 segments.right.x());
        QCOMPARE(selectionFrameHandleCenter(selection, SelectionResizeHandle::BottomRight, scale).x(),
                 segments.right.x());
        QCOMPARE(selectionFrameHandleCenter(selection, SelectionResizeHandle::BottomLeft, scale).y(),
                 segments.bottom.y());
        QCOMPARE(segments.right.x() * scale, qRound(segments.right.x() * scale));
        QCOMPARE(segments.bottom.y() * scale, qRound(segments.bottom.y() * scale));
    }

    void selectionFrameDoesNotPaintBelowAnyHandle()
    {
        const QRect selection(100, 200, 80, 60);
        const QRegion frameClip = selectionFrameClipRegion(selection, QRect(0, 0, 400, 400));

        QVERIFY(!frameClip.contains(selection.topLeft()));
        QVERIFY(!frameClip.contains(QPoint(selection.center().x(), selection.top())));
        QVERIFY(!frameClip.contains(selection.topRight()));
        QVERIFY(!frameClip.contains(QPoint(selection.right(), selection.center().y())));
        QVERIFY(!frameClip.contains(selection.bottomRight()));
        QVERIFY(!frameClip.contains(QPoint(selection.center().x(), selection.bottom())));
        QVERIFY(!frameClip.contains(selection.bottomLeft()));
        QVERIFY(!frameClip.contains(QPoint(selection.left(), selection.center().y())));
    }

    void recordingSelectionSkipsStillImageComposition()
    {
        QVERIFY(shouldComposeCaptureResult(false));
        QVERIFY(!shouldComposeCaptureResult(true));
    }

    void arrowKeysMapToSelectionNudges()
    {
        SelectionNudge nudge = selectionNudgeForKey(Qt::Key_Left, Qt::NoModifier);
        QVERIFY(nudge.valid);
        QCOMPARE(nudge.mode, SelectionNudgeMode::Move);
        QCOMPARE(nudge.delta, QPoint(-1, 0));

        nudge = selectionNudgeForKey(Qt::Key_Down, Qt::ShiftModifier);
        QCOMPARE(nudge.mode, SelectionNudgeMode::Move);
        QCOMPARE(nudge.delta, QPoint(0, 10));

        nudge = selectionNudgeForKey(Qt::Key_Right, Qt::ControlModifier);
        QCOMPARE(nudge.mode, SelectionNudgeMode::Resize);
        QCOMPARE(nudge.delta, QPoint(1, 0));

        nudge = selectionNudgeForKey(Qt::Key_Up, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(nudge.mode, SelectionNudgeMode::Resize);
        QCOMPARE(nudge.delta, QPoint(0, -10));

        // Keypad arrows behave like the regular ones.
        nudge = selectionNudgeForKey(Qt::Key_Up, Qt::KeypadModifier);
        QVERIFY(nudge.valid);
        QCOMPARE(nudge.delta, QPoint(0, -1));

        QVERIFY(!selectionNudgeForKey(Qt::Key_Left, Qt::AltModifier).valid);
        QVERIFY(!selectionNudgeForKey(Qt::Key_Left, Qt::MetaModifier).valid);
        QVERIFY(!selectionNudgeForKey(Qt::Key_A, Qt::NoModifier).valid);
    }

    void selectionNudgeMovesInsideTheBounds()
    {
        const QRect bounds(0, 0, 1920, 1080);
        const QRect selection(100, 200, 300, 150);
        QCOMPARE(nudgedSelection(selection, SelectionNudgeMode::Move, QPoint(1, 0), bounds),
                 QRect(101, 200, 300, 150));
        QCOMPARE(nudgedSelection(selection, SelectionNudgeMode::Move, QPoint(0, -10), bounds),
                 QRect(100, 190, 300, 150));
        // Clamped at every edge without changing the size.
        QCOMPARE(nudgedSelection(QRect(3, 4, 300, 150), SelectionNudgeMode::Move,
                                 QPoint(-10, -10), bounds),
                 QRect(0, 0, 300, 150));
        QCOMPARE(nudgedSelection(QRect(1615, 925, 300, 150), SelectionNudgeMode::Move,
                                 QPoint(10, 10), bounds),
                 QRect(1620, 930, 300, 150));
        // A selection covering the whole canvas stays put.
        QCOMPARE(nudgedSelection(bounds, SelectionNudgeMode::Move, QPoint(1, 1), bounds), bounds);
        // Bounds that do not start at the origin (virtual desktop offsets).
        QCOMPARE(nudgedSelection(QRect(-1915, 5, 100, 100), SelectionNudgeMode::Move,
                                 QPoint(-10, 0), QRect(-1920, 0, 3840, 1080)),
                 QRect(-1920, 5, 100, 100));
    }

    void selectionNudgeResizesTheRightAndBottomEdges()
    {
        const QRect bounds(0, 0, 1920, 1080);
        const QRect selection(100, 200, 300, 150);
        QCOMPARE(nudgedSelection(selection, SelectionNudgeMode::Resize, QPoint(1, 0), bounds),
                 QRect(100, 200, 301, 150));
        QCOMPARE(nudgedSelection(selection, SelectionNudgeMode::Resize, QPoint(-10, 0), bounds),
                 QRect(100, 200, 290, 150));
        QCOMPARE(nudgedSelection(selection, SelectionNudgeMode::Resize, QPoint(0, 10), bounds),
                 QRect(100, 200, 300, 160));
        QCOMPARE(nudgedSelection(selection, SelectionNudgeMode::Resize, QPoint(0, -1), bounds),
                 QRect(100, 200, 300, 149));
        // Never smaller than one pixel and never past the canvas edge.
        QCOMPARE(nudgedSelection(QRect(100, 200, 5, 5), SelectionNudgeMode::Resize,
                                 QPoint(-10, 0), bounds),
                 QRect(100, 200, 1, 5));
        QCOMPARE(nudgedSelection(QRect(100, 200, 5, 5), SelectionNudgeMode::Resize,
                                 QPoint(0, -10), bounds),
                 QRect(100, 200, 5, 1));
        QCOMPARE(nudgedSelection(QRect(1815, 1000, 100, 75), SelectionNudgeMode::Resize,
                                 QPoint(10, 10), bounds),
                 QRect(1815, 1000, 105, 80));
    }

    void selectionNudgeLabelsExistInEveryLanguage()
    {
        const QList<QByteArray> keys = {
            "autoLockSelection", "autoLockSelectionTip", "sheetNudgeSelection",
            "sheetResizeSelection", "sheetNudgeObject"
        };
        TranslationManager::setLanguage(TranslationManager::English, false);
        QHash<QByteArray, QString> english;
        for (const QByteArray &key : keys) {
            english.insert(key, TranslationManager::tr(key.constData()));
            QVERIFY2(english.value(key) != QString::fromLatin1(key), key.constData());
        }
        for (int language = 0; language < TranslationManager::LangCount; ++language) {
            if (language == TranslationManager::English)
                continue;
            TranslationManager::setLanguage(static_cast<TranslationManager::Language>(language), false);
            for (const QByteArray &key : keys)
                QVERIFY2(TranslationManager::tr(key.constData()) != english.value(key), key.constData());
        }
        TranslationManager::setLanguage(TranslationManager::Turkish, false);
        QVERIFY(TranslationManager::tr("autoLockSelection").contains(QStringLiteral("ç")));
    }

    void annotationPersistenceLabelsExistInEveryLanguage()
    {
        for (int language = 0; language < TranslationManager::LangCount; ++language) {
            TranslationManager::setLanguage(static_cast<TranslationManager::Language>(language), false);
            QVERIFY(!TranslationManager::rememberLastAnnotationTool().isEmpty());
            QVERIFY(!TranslationManager::rememberLastAnnotationToolHint().isEmpty());
            QVERIFY(!TranslationManager::drawingTools().isEmpty());
            QVERIFY(!TranslationManager::bottomToolbarControls().isEmpty());
        }
        TranslationManager::setLanguage(TranslationManager::Turkish, false);
        QVERIFY(TranslationManager::rememberLastAnnotationTool().contains(QStringLiteral("ı")));
    }

    void auditedTranslationsDoNotFallBackToEnglish()
    {
        const QList<QByteArray> keys = {
            "ocrLanguagePackMissing", "uploadAuthHelpYandex",
            "uploadAuthHelpGoogleDrive", "uploadAuthHelpApiKey",
            "uploadErrorYandexScopeMissing", "uploadErrorGoogleAuthFailed",
            "uploadErrorApiKeyMissing", "toolFontSize", "openFolder",
            "recordingStopShort", "recordingDetails", "ocrAutomatic",
            "captureHintDrag", "captureHintScreen", "captureHintRecording",
            "captureHintCopy", "captureHintSave", "captureHintCancel",
            "captureHintQuickSettings",
            "showCaptureHints", "showCaptureHintsTip", "notificationOpenFolder",
            "gifFpsLabel", "videoFpsLabel"
        };
        TranslationManager::setLanguage(TranslationManager::English, false);
        QHash<QByteArray, QString> english;
        for (const QByteArray &key : keys) english.insert(key, TranslationManager::tr(key.constData()));
        for (int language = TranslationManager::German; language < TranslationManager::LangCount; ++language) {
            TranslationManager::setLanguage(static_cast<TranslationManager::Language>(language), false);
            for (const QByteArray &key : keys)
                QVERIFY2(TranslationManager::tr(key.constData()) != english.value(key), key.constData());
        }
    }
};

QTEST_APPLESS_MAIN(CaptureInteractionPolicyTests)
#include "CaptureInteractionPolicyTests.moc"
