import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: overlay
    required property var controller

    readonly property color ink: "#182535"
    readonly property color muted: "#526478"
    readonly property color surface: "#fbfcfe"
    readonly property color rule: "#d7e0e9"
    readonly property color accent: "#1758a6"
    readonly property color canvasShade: "#720e1c2b"
    readonly property int gutter: 16
    property bool clipboard: false
    readonly property bool canAsk: controller.config.provider === "openai" && controller.config.apiVision
    readonly property rect marked: drag.pressed ? drag.box : controller.selectionReady ? controller.selection : Qt.rect(0, 0, 0, 0)
    readonly property bool markedVisible: !clipboard && marked.width > 0 && marked.height > 0
    property bool readingOriginal: false
    property bool readingPanel: false
    readonly property bool canPlace: !clipboard && controller.positionedTranslations.length > 0
        && controller.currentAction === "translate"
    readonly property bool showingInPlace: canPlace && !readingPanel && !readingOriginal && !editing
    property bool editing: false
    property string draft: ""
    readonly property bool showSource: readingOriginal || controller.translatedText.length === 0

    function resetEditor() {
        editing = false
        readingOriginal = false
        readingPanel = false
        draft = ""
    }

    function editSource() {
        draft = controller.extractedText
        readingOriginal = true
        editing = true
        resultText.forceActiveFocus()
        resultText.cursorPosition = resultText.length
    }

    function submitDraft() {
        if (!editing || !draft.trim().length || controller.processing) return
        const text = draft
        editing = false
        readingOriginal = false
        controller.translateText(text)
    }
    readonly property string result: controller.currentAction === "ask" ? controller.answer
        : showSource ? controller.extractedText : controller.translatedText

    component ActionButton: Button {
        id: button
        property string tone: "plain"
        readonly property bool prominent: tone === "primary"
        readonly property bool selected: tone === "selected"
        implicitHeight: 34
        leftPadding: 11
        rightPadding: 11
        hoverEnabled: true
        font.pixelSize: 13
        font.weight: prominent || selected ? Font.DemiBold : Font.Medium
        contentItem: Text {
            text: button.text
            font: button.font
            color: !button.enabled ? "#6b7786" : button.prominent ? "#ffffff" : (button.selected ? overlay.accent : overlay.ink)
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 6
            color: !button.enabled ? (button.prominent ? "#e8edf3" : "transparent")
                : button.prominent ? (button.down ? "#103d73" : button.hovered ? "#134b8e" : overlay.accent)
                : button.down ? "#dce8f5" : button.hovered || button.selected ? "#eaf1f9" : "transparent"
            border.width: button.visualFocus ? 2 : 0
            border.color: button.prominent && button.enabled ? "#b5d8ff" : overlay.accent
        }
    }

    Rectangle { anchors.fill: parent; color: overlay.clipboard ? "#edf2f8" : "#111b29" }
    Image {
        anchors.fill: parent
        source: controller.imageSource
        fillMode: Image.Stretch
        visible: !overlay.clipboard
    }

    // Shade outside the selection only; the source stays readable at full contrast.
    Rectangle { visible: !overlay.clipboard; anchors.top: parent.top; width: parent.width; height: overlay.markedVisible ? overlay.marked.y : parent.height; color: overlay.canvasShade }
    Rectangle { visible: overlay.markedVisible; y: overlay.marked.y + overlay.marked.height; width: parent.width; height: Math.max(0, parent.height - y); color: overlay.canvasShade }
    Rectangle { visible: overlay.markedVisible; y: overlay.marked.y; width: overlay.marked.x; height: overlay.marked.height; color: overlay.canvasShade }
    Rectangle { visible: overlay.markedVisible; x: overlay.marked.x + overlay.marked.width; y: overlay.marked.y; width: Math.max(0, parent.width - x); height: overlay.marked.height; color: overlay.canvasShade }

    MouseArea {
        id: drag
        anchors.fill: parent
        enabled: !controller.selectionReady && !overlay.clipboard
        cursorShape: Qt.CrossCursor
        property point start: Qt.point(0, 0)
        readonly property real endX: Math.max(0, Math.min(width, mouseX))
        readonly property real endY: Math.max(0, Math.min(height, mouseY))
        readonly property rect box: Qt.rect(Math.min(start.x, endX), Math.min(start.y, endY), Math.abs(endX - start.x), Math.abs(endY - start.y))
        onPressed: function(mouse) { start = Qt.point(mouse.x, mouse.y) }
        onReleased: controller.finishSelection(box.x, box.y, box.width, box.height)
    }

    Rectangle {
        visible: overlay.markedVisible
        x: overlay.marked.x; y: overlay.marked.y
        width: overlay.marked.width; height: overlay.marked.height
        color: "transparent"
        border.width: 2
        border.color: "#61b9fc"
    }

    Rectangle {
        visible: !controller.selectionReady && !overlay.clipboard && !drag.pressed
        anchors.top: parent.top
        anchors.topMargin: overlay.gutter
        anchors.horizontalCenter: parent.horizontalCenter
        width: selectTools.implicitWidth + 24
        height: 50
        radius: 12
        color: overlay.surface
        border.color: overlay.rule
        RowLayout {
            id: selectTools
            anchors.centerIn: parent
            spacing: 10
            Text { text: controller.statusText; font.pixelSize: 14; font.weight: Font.DemiBold; color: overlay.ink }
            ActionButton {
                objectName: "selectWholeScreen"
                text: controller.currentAction === "translate" ? "全屏翻译" : "选择全屏"
                onClicked: controller.finishSelection(0, 0, overlay.width, overlay.height)
            }
            ActionButton { text: "取消 (Esc)"; onClicked: controller.cancelSession() }
        }
    }

    Item {
        visible: overlay.showingInPlace
        x: controller.selection.x
        y: controller.selection.y
        width: controller.selection.width
        height: controller.selection.height
        clip: true

        Repeater {
            model: overlay.showingInPlace ? controller.positionedTranslations : []
            delegate: Rectangle {
                id: placed
                objectName: "positionedTranslation"
                required property var modelData
                x: modelData.rect.x * parent.width
                y: modelData.rect.y * parent.height
                width: modelData.rect.width * parent.width
                height: modelData.rect.height * parent.height
                color: modelData.background
                clip: true
                Text {
                    anchors.fill: parent
                    anchors.leftMargin: 1
                    anchors.rightMargin: 1
                    text: placed.modelData.text
                    textFormat: Text.PlainText
                    color: placed.modelData.foreground
                    font.pixelSize: Math.min(24, Math.max(12, Math.round(placed.modelData.lineHeight * controller.selection.height * 1.25)))
                    minimumPixelSize: 12
                    fontSizeMode: Text.Fit
                    wrapMode: Text.Wrap
                    maximumLineCount: Math.max(1, Math.floor(height / minLineMetrics.height))
                    elide: Text.ElideRight
                    FontMetrics { id: minLineMetrics; font.pixelSize: 12 }
                    verticalAlignment: Text.AlignVCenter
                }
                HoverHandler { id: blockHover }
                ToolTip.visible: blockHover.hovered
                ToolTip.delay: 700
                ToolTip.timeout: 4500
                ToolTip.text: placed.modelData.text
            }
        }
    }

    function nearSelection(rect, w, h) {
        const gap = 12
        const maxX = Math.max(gutter, width - gutter - w)
        const maxY = Math.max(gutter, height - gutter - h)
        const x = Math.min(maxX, Math.max(gutter, rect.x))
        const y = Math.min(maxY, Math.max(gutter, rect.y))
        const right = rect.x + rect.width + gap
        const left = rect.x - gap - w
        const below = rect.y + rect.height + gap
        const above = rect.y - gap - h
        if (right <= maxX) return Qt.point(right, y)
        if (left >= gutter) return Qt.point(left, y)
        if (below <= maxY) return Qt.point(x, below)
        if (above >= gutter) return Qt.point(x, above)
        // A full-screen selection has no free band. Prefer the corner that hides the least text.
        if (!showingInPlace) return Qt.point(maxX, maxY)
        const candidates = [Qt.point(maxX, maxY), Qt.point(maxX, gutter),
                            Qt.point(gutter, maxY), Qt.point(gutter, gutter)]
        let best = candidates[0]
        let lowest = Infinity
        for (const point of candidates) {
            let overlap = 0
            for (const block of controller.positionedTranslations) {
                const left = rect.x + block.rect.x * rect.width
                const top = rect.y + block.rect.y * rect.height
                const right = left + block.rect.width * rect.width
                const bottom = top + block.rect.height * rect.height
                overlap += Math.max(0, Math.min(right, point.x + w) - Math.max(left, point.x))
                    * Math.max(0, Math.min(bottom, point.y + h) - Math.max(top, point.y))
            }
            if (overlap < lowest) {
                lowest = overlap
                best = point
            }
        }
        return best
    }

    Rectangle {
        id: panel
        objectName: "selectionResultPanel"
        visible: overlay.clipboard || controller.selectionReady
        width: Math.min(overlay.clipboard ? 560 : 472, overlay.width - 2 * overlay.gutter)
        height: content.implicitHeight + 28
        readonly property point dock: overlay.clipboard
            ? Qt.point((overlay.width - width) / 2, (overlay.height - height) / 2)
            : overlay.nearSelection(controller.selection, width, height)
        x: dock.x
        y: dock.y
        radius: 14
        color: overlay.surface
        border.color: overlay.rule

        ColumnLayout {
            id: content
            anchors.fill: parent
            anchors.margins: 14
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Text {
                    Layout.fillWidth: true
                    text: overlay.clipboard ? "剪贴板翻译" : controller.currentAction === "ask" ? "问屏幕" : controller.currentAction === "extract" ? "文字提取"
                        : controller.extractedText || controller.translatedText || controller.currentAction === "translate" ? "选区翻译" : "选区截图"
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                    color: overlay.ink
                }
                ActionButton { objectName: "selectionReselect"; visible: !overlay.clipboard; text: "重选"; onClicked: { overlay.resetEditor(); controller.reselect() } }
                ActionButton { text: "关闭"; onClicked: controller.cancelSession(); ToolTip.visible: hovered; ToolTip.text: "关闭蒙版 (Esc)" }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Text {
                    objectName: "selectionStatus"
                    Layout.fillWidth: true
                    color: controller.statusText.includes("失败") || controller.statusText.includes("不支持") ? "#9a352a" : overlay.muted
                    text: controller.statusText
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    maximumLineCount: 4
                    elide: Text.ElideRight
                    font.pixelSize: 13
                }
                ActionButton {
                    objectName: "selectionScope"
                    visible: controller.scopeAvailable && !overlay.editing
                    enabled: !controller.processing
                    text: controller.allText ? "全部文字" : "仅正文"
                    Accessible.name: "翻译范围：" + text
                    ToolTip.visible: hovered
                    ToolTip.text: "选择是否翻译用户名和操作栏等界面文字"
                    onClicked: scopeMenu.open()
                    Menu {
                        id: scopeMenu
                        y: parent.height + 4
                        MenuItem { text: "仅正文"; enabled: controller.allText; onTriggered: { overlay.readingOriginal = false; controller.changeTextScope(false) } }
                        MenuItem { text: "全部文字"; enabled: !controller.allText; onTriggered: { overlay.readingOriginal = false; controller.changeTextScope(true) } }
                    }
                }
                ActionButton {
                    objectName: "selectionTarget"
                    visible: controller.sessionTargetAvailable && !overlay.editing
                    enabled: !controller.processing
                    text: controller.sessionTarget === "en" ? "译成英语" : controller.sessionTarget === "zh-Hans" ? "译成简中" : "目标语言"
                    ToolTip.visible: hovered
                    ToolTip.text: "只更改本次翻译的目标语言"
                    onClicked: languageMenu.open()
                    Menu {
                        id: languageMenu
                        y: parent.height + 4
                        MenuItem { text: "简体中文"; enabled: controller.sessionTarget !== "zh-Hans"; onTriggered: { overlay.readingOriginal = false; controller.changeSessionTarget("zh-Hans") } }
                        MenuItem { text: "英语"; enabled: controller.sessionTarget !== "en"; onTriggered: { overlay.readingOriginal = false; controller.changeSessionTarget("en") } }
                    }
                }
            }
            ProgressBar {
                Layout.fillWidth: true
                visible: controller.processing
                indeterminate: visible
                Accessible.name: "正在处理选区"
            }

            RowLayout {
                visible: !overlay.editing && controller.currentAction !== "ask" && controller.translatedText.length > 0
                spacing: 4
                ActionButton {
                    objectName: "selectionInPlaceTab"
                    text: "原位"
                    visible: overlay.canPlace
                    tone: overlay.showingInPlace ? "selected" : "plain"
                    onClicked: { overlay.readingOriginal = false; overlay.readingPanel = false }
                }
                ActionButton {
                    objectName: "selectionTranslationTab"
                    text: "译文"
                    tone: overlay.showSource || overlay.showingInPlace ? "plain" : "selected"
                    onClicked: { overlay.readingOriginal = false; overlay.readingPanel = true }
                }
                ActionButton {
                    objectName: "selectionOriginalTab"
                    text: "原文"
                    enabled: controller.extractedText.length > 0
                    tone: overlay.showSource ? "selected" : "plain"
                    onClicked: overlay.readingOriginal = true
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: overlay.rule; visible: reader.visible }
            ScrollView {
                id: reader
                objectName: "selectionResultReader"
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(Math.max(overlay.editing ? 110 : 0, resultText.implicitHeight), Math.max(100, Math.min(300, overlay.height - 275)))
                visible: overlay.editing || (!overlay.showingInPlace && overlay.result.length > 0)
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ScrollBar.vertical.policy: contentHeight > height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                TextArea {
                    id: resultText
                    objectName: "selectionResultText"
                    width: reader.availableWidth
                    readOnly: !overlay.editing
                    selectByMouse: true
                    text: overlay.editing ? overlay.draft : overlay.result
                    placeholderText: overlay.editing ? "在这里粘贴或修正原文" : ""
                    onTextChanged: if (overlay.editing) overlay.draft = text
                    Keys.onReturnPressed: function(event) {
                        if (overlay.editing && (event.modifiers & Qt.ControlModifier)) overlay.submitDraft()
                        else event.accepted = false
                    }
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    color: overlay.ink
                    selectionColor: "#cfe4ff"
                    selectedTextColor: overlay.ink
                    padding: 5
                    rightPadding: 15
                    font.pixelSize: 16
                    background: null
                    Accessible.name: overlay.editing ? "编辑原文" : controller.currentAction === "ask" ? "屏幕问答结果" : overlay.showSource ? "原文" : "翻译结果"
                    Connections {
                        target: overlay
                        function onShowSourceChanged() {
                            if (reader.contentItem) reader.contentItem.contentY = 0
                        }
                    }
                }
            }

            RowLayout {
                visible: controller.currentAction === "ask" && overlay.canAsk
                Layout.fillWidth: true
                TextField {
                    id: question
                    Layout.fillWidth: true
                    placeholderText: "输入有关选区的问题"
                    enabled: !controller.processing
                    onAccepted: if (text.trim().length > 0) controller.submitQuestion(text)
                    Component.onCompleted: if (parent.visible) forceActiveFocus()
                }
                ActionButton {
                    text: "发送"
                    tone: "primary"
                    enabled: question.enabled && question.text.trim().length > 0
                    onClicked: controller.submitQuestion(question.text)
                }
            }
            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: overlay.rule }
            RowLayout {
                Layout.fillWidth: true
                ActionButton {
                    id: more
                    objectName: "selectionMore"
                    visible: !overlay.clipboard && !overlay.editing
                    text: "更多操作"
                    onClicked: actions.open()
                    Menu {
                        id: actions
                        width: 224
                        y: -height - 5
                        MenuItem { text: "重新识别并翻译"; onTriggered: { overlay.resetEditor(); controller.runAction("translate") } }
                        MenuItem { text: "仅提取文字"; onTriggered: { overlay.readingOriginal = true; controller.runAction("extract") } }
                        MenuItem { text: "问屏幕"; height: overlay.canAsk ? implicitHeight : 0; visible: overlay.canAsk; onTriggered: { question.clear(); controller.runAction("ask"); if (overlay.canAsk) question.forceActiveFocus() } }
                        MenuSeparator {}
                        MenuItem { text: "复制截图"; onTriggered: controller.copyImage() }
                        MenuItem { text: "保存原图"; onTriggered: controller.saveOriginal() }
                        MenuItem { text: "截图小窗"; onTriggered: controller.openSnapshotWindow() }
                        MenuSeparator {}
                        MenuItem {
                            objectName: "selectionOpenMain"
                            text: "打开主界面"
                            onTriggered: controller.showMainWindow()
                        }
                    }
                }
                ActionButton {
                    objectName: "selectionEdit"
                    visible: controller.currentAction !== "ask" && !controller.processing
                        && (overlay.editing || overlay.clipboard || (overlay.showSource && controller.extractedText.length > 0))
                    text: overlay.editing ? "取消编辑" : controller.extractedText.length ? "编辑原文" : "输入原文"
                    onClicked: {
                        if (overlay.editing) overlay.editing = false
                        else overlay.editSource()
                    }
                }
                Item { Layout.fillWidth: true }
                ActionButton {
                    objectName: "selectionPrimary"
                    visible: controller.currentAction !== "ask" && (!overlay.clipboard || overlay.editing || controller.processing || overlay.result.length > 0)
                    text: overlay.editing ? "离线翻译原文" : overlay.result.length ? (overlay.showSource ? "复制原文" : "复制译文")
                        : controller.processing ? "处理中…" : controller.currentAction === "translate" ? "重试翻译" : "翻译选区"
                    tone: "primary"
                    enabled: !controller.processing && (overlay.editing ? overlay.draft.trim().length > 0 : !overlay.clipboard || overlay.result.length > 0)
                    onClicked: {
                        if (overlay.editing) overlay.submitDraft()
                        else if (!overlay.result.length) {
                            overlay.readingOriginal = false
                            controller.runAction("translate")
                        } else if (overlay.showSource) controller.copyOriginal()
                        else controller.copyTranslated()
                    }
                }
            }
        }
    }
}
