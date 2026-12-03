import QtQuick
import QtTest
import "../qml" as Alt

Item {
    id: surface
    width: 1440
    height: 900

    QtObject {
        id: controller
        property bool recording: false
        property bool recordingPending: false
        property bool selectionReady: true
        property bool hasRecording: false
        property bool liveMode: false
        property bool continuousCaptureAvailable: false
        property bool processing: false
        property var positionedTranslations: []
        property bool scopeAvailable: false
        property bool allText: false
        property bool sessionTargetAvailable: false
        property string sessionTarget: "zh-Hans"
        function changeSessionTarget(target) { sessionTarget = target }
        function changeTextScope(all) { allText = all }
        property string imageSource: ""
        property string statusText: "翻译完成"
        property string currentAction: "translate"
        property string extractedText: "A short source paragraph."
        property string translatedText: ("这是一段需要滚动阅读的测试译文。\n\n").repeat(40)
        property string answer: ""
        property rect selection: Qt.rect(28, 92, 470, 245)
        property var config: ({provider: "offline", apiVision: false})
        property string copied: ""
        property string submitted: ""
        function translateText(value) { submitted = value }
        function copyOriginal() { copied = "source" }
        function copyTranslated() { copied = "translation" }
        function reselect() { selectionReady = false }
        property bool mainWindowRequested: false
        function showMainWindow() { mainWindowRequested = true }
    }

    Alt.SelectionOverlay { id: overlay; anchors.fill: parent; controller: controller }

    TestCase {
        name: "SelectionOverlay"
        when: windowShown

        function test_readCopyAndReselect() {
            const reader = findChild(overlay, "selectionResultReader")
            const text = findChild(overlay, "selectionResultText")
            const copy = findChild(overlay, "selectionPrimary")
            tryCompare(text, "text", controller.translatedText)
            wait(40)
            verify(reader.contentItem.contentHeight > reader.height)
            mouseClick(copy)
            compare(controller.copied, "translation")
            mouseClick(findChild(overlay, "selectionOriginalTab"))
            compare(text.text, controller.extractedText)
            mouseClick(copy)
            compare(controller.copied, "source")
            mouseClick(findChild(overlay, "selectionEdit"))
            verify(!text.readOnly)
            text.selectAll()
            keyClick(Qt.Key_B)
            compare(text.text, "b")
            mouseClick(copy)
            compare(controller.submitted, "b")
            verify(text.readOnly)
            mouseClick(findChild(overlay, "selectionTranslationTab"))
            compare(text.text, controller.translatedText)
            mouseClick(findChild(overlay, "selectionReselect"))
            verify(!findChild(overlay, "selectionResultPanel").visible)
        }

        function test_openMainWindowEntry() {
            controller.selectionReady = true
            controller.mainWindowRequested = false
            mouseClick(findChild(overlay, "selectionMore"))
            const entry = findChild(overlay, "selectionOpenMain")
            verify(!!entry)
            compare(entry.text, "打开主界面")
            tryCompare(entry, "visible", true)
            mouseClick(entry)
            verify(controller.mainWindowRequested)
            controller.mainWindowRequested = false
        }

        function test_clipboardEditor() {
            const currentOriginal = controller.extractedText
            const currentTranslation = controller.translatedText
            controller.extractedText = ""
            controller.translatedText = ""
            controller.selectionReady = false
            overlay.clipboard = true
            const text = findChild(overlay, "selectionResultText")
            const copy = findChild(overlay, "selectionPrimary")
            verify(findChild(overlay, "selectionResultPanel").visible)
            verify(!findChild(overlay, "selectionMore").visible)
            mouseClick(findChild(overlay, "selectionEdit"))
            verify(!copy.enabled)
            keyClick(Qt.Key_A)
            compare(text.text, "a")
            mouseClick(copy)
            compare(controller.submitted, "a")
            overlay.clipboard = false
            controller.selectionReady = true
            controller.extractedText = currentOriginal
            controller.translatedText = currentTranslation
            wait(40)
        }

        function test_sessionControls() {
            controller.selectionReady = true
            controller.scopeAvailable = true
            controller.sessionTargetAvailable = true
            const scope = findChild(overlay, "selectionScope")
            const target = findChild(overlay, "selectionTarget")
            compare(scope.text, "仅正文")
            compare(target.text, "译成简中")
            controller.changeTextScope(true)
            controller.changeSessionTarget("en")
            compare(scope.text, "全部文字")
            compare(target.text, "译成英语")
            controller.processing = true
            verify(!scope.enabled && !target.enabled)
            controller.processing = false
            controller.scopeAvailable = false
            controller.sessionTargetAvailable = false
        }

        function test_inPlaceAndReader() {
            controller.selectionReady = true
            controller.positionedTranslations = [{rect: Qt.rect(0.2, 0.3, 0.6, 0.15),
                lineHeight: 0.12, background: "#ffffff", foreground: "#101820", text: "原位译文"}]
            tryCompare(overlay, "showingInPlace", true)
            const reader = findChild(overlay, "selectionResultReader")
            verify(!reader.visible)
            mouseClick(findChild(overlay, "selectionTranslationTab"))
            verify(reader.visible)
            verify(!overlay.showingInPlace)
            wait(40)
            mouseClick(findChild(overlay, "selectionInPlaceTab"))
            verify(overlay.showingInPlace)
            verify(!reader.visible)
            controller.positionedTranslations = []
            overlay.resetEditor()
            wait(40)
        }

        function test_bounds_data() {
            return [
                {tag: "wide", w: 1440, h: 900},
                {tag: "compact", w: 800, h: 500}
            ]
        }

        function test_bounds(data) {
            surface.width = data.w
            surface.height = data.h
            controller.selectionReady = true
            const panel = findChild(overlay, "selectionResultPanel")
            for (const selection of [Qt.rect(0, 0, data.w, data.h), Qt.rect(data.w - 50, data.h - 60, 50, 60)]) {
                controller.selection = selection
                wait(30)
                verify(panel.x >= 16 && panel.x + panel.width <= data.w - 16)
                verify(panel.y >= 16 && panel.y + panel.height <= data.h - 16)
            }
            controller.selection = Qt.rect(28, 92, 470, 245)
            surface.width = 1440
            surface.height = 900
        }
    }
}
