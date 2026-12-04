import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window

ApplicationWindow {
    id: root
    // Pinned stays true after the overlay hands the window back to the settings
    // page, so a background launch does not hide the window the user just opened.
    property bool pinnedSettings: false
    readonly property var appController: controller
    property bool overlayMode: controller.overlayOpen
    // The overlay jumps the window to the capture screen; remember where the settings
    // page was so it can go back after the result panel closes.
    property rect windowedGeometry: Qt.rect(0, 0, 0, 0)
    property bool hadWindowedGeometry: false
    // Whether the window was minimized when the overlay took over, so it can go back
    // to the same state instead of popping up over the result just produced.
    property bool windowWasMinimized: false
    // Qt writes platform state changes back into `visibility`, which silently breaks a
    // binding on it, so the window state is driven imperatively from the overlay
    // transitions instead of declared. The 0.2.4 corner bug was exactly that binding
    // dying on the first fullscreen round trip.
    title: "Alt-Trans 屏幕助理"
    color: overlayMode ? "#111318" : "#f5f7fb"
    width: 760
    height: 540
    minimumWidth: 620
    minimumHeight: 440
    Component.onCompleted: root.visible = !launchInBackground
    onOverlayModeChanged: {
        if (overlayMode) {
            root.windowWasMinimized = root.visibility === Window.Minimized
            if (root.visible && root.visibility !== Window.FullScreen) {
                root.windowedGeometry = Qt.rect(root.x, root.y, root.width, root.height)
                root.hadWindowedGeometry = true
            }
            // Cover the capture screen before switching to full screen. Without this the
            // first frame is painted where the settings window sat, which reads as a jump
            // to that screen's top-left corner. Full screen already hides the window
            // completely, so there is nothing left to minimize.
            if (root.visible && !root.windowWasMinimized) {
                root.x = Screen.virtualX
                root.y = Screen.virtualY
                root.width = Screen.width
                root.height = Screen.height
            }
            root.visibility = Window.FullScreen
            Qt.callLater(function() { root.raise(); root.requestActivate() })
            return
        }
        if (root.windowWasMinimized) {
            root.windowWasMinimized = false
            root.visibility = Window.Minimized
            return
        }
        if (root.pinnedSettings || !launchInBackground) {
            root.visibility = Window.Windowed
            Qt.callLater(root.restoreWindowedGeometry)
        } else {
            root.visibility = Window.Hidden
        }
    }

    function restoreWindowedGeometry() {
        if (!root.visible) return
        if (root.hadWindowedGeometry && root.windowedGeometry.width > 0) {
            root.width = root.windowedGeometry.width
            root.height = root.windowedGeometry.height
            root.x = root.windowedGeometry.x
            root.y = root.windowedGeometry.y
        } else {
            root.centerOnScreen()
        }
        root.raise()
    }

    // The screenshot is taken before the overlay appears, so clicking 开始框选 with the
    // settings page still on screen captures the app itself on top of the very text that
    // is meant to be translated. Minimise first, then capture: the overlay covers the
    // whole screen anyway, and the window stays minimised when the overlay closes.
    function startSelection() {
        if (root.visible && root.visibility !== Window.Minimized) {
            root.windowWasMinimized = true
            root.visibility = Window.Minimized
            selectionDelay.restart()
        } else {
            controller.showOverlay()
        }
    }

    Timer {
        id: selectionDelay
        interval: 350
        repeat: false
        onTriggered: controller.showOverlay()
    }

    function centerOnScreen() {
        // A fullscreen window ignores position requests, so leave fullscreen first.
        if (root.visibility === Window.FullScreen) root.visibility = Window.Windowed
        const target = Qt.rect(Screen.virtualX, Screen.virtualY, Screen.width, Screen.height)
        root.x = Math.round(target.x + (target.width - root.width) / 2)
        root.y = Math.round(target.y + (target.height - root.height) / 2)
        root.raise()
    }

    menuBar: MenuBar {
        // The overlay draws the screenshot into the window's content area; a visible
        // menu bar would shrink it and shift every in-place translation.
        visible: !root.overlayMode
        Menu {
            title: "会话"
            MenuItem { text: "开始框选"; onTriggered: root.startSelection() }
            MenuItem { text: "翻译剪贴板"; onTriggered: controller.openClipboardTranslation() }
            MenuItem {
                visible: controller.sessionResumable
                text: "返回翻译结果"
                onTriggered: controller.resumeOverlay()
            }
            MenuSeparator {}
            MenuItem { text: "把窗口移回屏幕中间"; onTriggered: root.centerOnScreen() }
            MenuItem { text: "关闭窗口"; onTriggered: root.close() }
            MenuItem { text: "退出 Alt-Trans"; onTriggered: Qt.quit() }
        }
        Menu {
            title: "选项"
            Menu {
                title: "目标语言"
                MenuItem {
                    text: "简体中文"
                    checkable: true
                    checked: controller.config.targetLanguage === "zh-Hans"
                    onTriggered: controller.config.targetLanguage = "zh-Hans"
                }
                MenuItem {
                    text: "English"
                    checkable: true
                    checked: controller.config.targetLanguage === "en"
                    onTriggered: controller.config.targetLanguage = "en"
                }
            }
            Menu {
                title: "翻译源"
                MenuItem {
                    text: "离线模型"
                    checkable: true
                    checked: controller.config.provider === "offline"
                    onTriggered: controller.config.provider = "offline"
                }
                MenuItem {
                    text: "OpenAI 兼容 API"
                    checkable: true
                    checked: controller.config.provider === "openai"
                    onTriggered: controller.config.provider = "openai"
                }
            }
            MenuSeparator {}
            Menu {
                title: "空闲释放模型"
                MenuItem {
                    text: "不释放"
                    checkable: true
                    checked: controller.config.modelIdleMinutes === 0
                    onTriggered: controller.config.modelIdleMinutes = 0
                }
                Repeater {
                    model: [5, 15, 30, 60]
                    MenuItem {
                        text: modelData + " 分钟后"
                        checkable: true
                        checked: controller.config.modelIdleMinutes === modelData
                        onTriggered: controller.config.modelIdleMinutes = modelData
                    }
                }
                MenuItem {
                    text: "每次翻译后立即释放"
                    checkable: true
                    checked: controller.config.modelIdleMinutes === -1
                    onTriggered: controller.config.modelIdleMinutes = -1
                }
            }
            MenuItem {
                visible: Qt.platform.os !== "windows"
                text: "登录时启动"
                checkable: true
                checked: controller.config.autoStart
                onTriggered: controller.config.autoStart = checked
            }
            MenuItem { text: "打开配置文件夹"; onTriggered: controller.openConfigFolder() }
            MenuItem {
                visible: Qt.platform.os !== "windows"
                text: "在系统设置中修改快捷键"
                onTriggered: controller.openSystemShortcutsSettings()
            }
        }
        Menu {
            title: "帮助"
            MenuItem { text: "快捷键说明"; onTriggered: shortcutDialog.open() }
            MenuItem { text: "关于 Alt-Trans"; onTriggered: aboutDialog.open() }
            MenuItem {
                text: "GitHub 发布页"
                onTriggered: Qt.openUrlExternally("https://github.com/kamjin3086/alt-trans/releases")
            }
        }
    }

    Dialog {
        id: aboutDialog
        title: "关于 Alt-Trans"
        modal: true
        standardButtons: Dialog.Close
        anchors.centerIn: Overlay.overlay
        ColumnLayout {
            spacing: 6
            Label { text: "Alt-Trans " + Qt.application.version; font.bold: true; font.pixelSize: 18 }
            Label { text: "离线中英屏幕翻译"; color: "#526478" }
            Label {
                Layout.topMargin: 10
                Layout.preferredWidth: 360
                wrapMode: Text.Wrap
                text: "截图、文字识别与翻译全部在本机完成；默认离线模式不上传截图或文字。"
            }
            Label {
                Layout.preferredWidth: 360
                wrapMode: Text.Wrap
                color: "#526478"
                text: "源码采用 MIT 许可证；内置第三方库与下载的模型遵循各自上游条款。"
            }
            Label {
                text: '<a href="https://github.com/kamjin3086/alt-trans">github.com/kamjin3086/alt-trans</a>'
                onLinkActivated: Qt.openUrlExternally(link)
            }
        }
    }

    Dialog {
        id: shortcutDialog
        title: "快捷键"
        modal: true
        standardButtons: Dialog.Close
        anchors.centerIn: Overlay.overlay
        GridLayout {
            columns: 2
            columnSpacing: 18
            rowSpacing: 8
            Label { text: controller.config.shortcut; font.bold: true }
            Label {
                text: Qt.platform.os === "windows" ? "打开框选（本应用注册，可在下方修改）"
                    : "打开框选（由 GNOME 系统快捷键托管）"
            }
            Label { text: "Super+Shift+W"; font.bold: true }
            Label { text: "翻译剪贴板内容" }
            Label { text: "Esc"; font.bold: true }
            Label { text: "关闭框选蒙版" }
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: root.overlayMode
        onActivated: controller.cancelSession()
    }

    Connections {
        target: controller
        // The hotkey goes through the window as well, so the capture never contains the
        // app itself and there is no window geometry to put back afterwards.
        function onCaptureRequested() { root.startSelection() }
        function onMainWindowRequested() {
            root.pinnedSettings = true
            Qt.callLater(function() { root.raise(); root.requestActivate() })
        }
        function onClipboardReadRequested() {
            if (clipboardContent.item) clipboardContent.item.resetEditor()
            clipboardWindow.requestActivate()
            if (clipboardWindow.active) Qt.callLater(function() { controller.readClipboard() })
        }
        function onToast(message) {
            if (clipboardWindow.visible) {
                clipboardWindow.feedback = message
                clipboardFeedbackTimer.restart()
            } else if (snapshotWindow.visible && !root.overlayMode) {
                snapshotWindow.feedback = message
                snapshotFeedbackTimer.restart()
            } else {
                toast.message = message
                toastTimer.restart()
            }
        }
        function onRequestSnapshotWindow(source) {
            snapshotWindow.snapshotZoom = 1.0
            snapshotWindow.feedback = ""
            snapshotImage.source = source
            snapshotWindow.show()
            controller.cancelSession()
            snapshotWindow.requestActivate()
        }
    }

    Timer { id: toastTimer; interval: 2600 }
    Rectangle {
        id: toast
        visible: toastTimer.running
        z: 50
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        radius: 10
        color: "#252a35"
        width: Math.min(parent.width - 48, toastText.implicitWidth + 36)
        height: 40
        Text { id: toastText; anchors.centerIn: parent; text: toast.message; color: "white"; font.pixelSize: 14 }
        property string message: ""
    }

    Loader {
        anchors.fill: parent
        sourceComponent: overlayMode ? overlayComponent : settingsComponent
    }

    Component {
        id: settingsComponent
        Rectangle {
            color: "#f5f7fb"
            // Drag the window from the header band, the way a title bar works.
            // Declared before the layout so it sits underneath: the buttons keep
            // their own clicks, and Labels never take mouse events, so pressing
            // the blank space or the product name starts a system move. The band
            // is measured from the window edge because the header is nested in
            // the layout and cannot be anchored to from here.
            MouseArea {
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                height: 96
                acceptedButtons: Qt.LeftButton
                // Returns false where the platform has no system move; the window
                // keeps its own title bar there, so pressing simply does nothing.
                onPressed: root.startSystemMove()
            }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 32
                spacing: 20
                RowLayout {
                    id: settingsHeader
                    Layout.fillWidth: true
                    ColumnLayout { Layout.fillWidth: true; spacing: 4
                        Label { text: "Alt-Trans"; font.pixelSize: 30; font.bold: true; color: "#151a24" }
                        Label { text: "快捷、安静、随时可用的屏幕助理"; color: "#687386"; font.pixelSize: 14 }
                    }
                    Button { text: "翻译剪贴板"; onClicked: controller.openClipboardTranslation() }
                    Button { text: "返回翻译结果"; visible: controller.sessionResumable; onClicked: controller.resumeOverlay() }
                    Button { text: "开始框选"; highlighted: true; onClicked: controller.showOverlay() }
                }
                Rectangle { Layout.fillWidth: true; height: 1; color: "#dce1ea" }
                TabBar {
                    id: settingsTabs
                    Layout.fillWidth: true
                    TabButton { text: "通用" }
                    TabButton { text: "翻译与模型" }
                    TabButton { text: "离线资源" }
                }
                StackLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    currentIndex: settingsTabs.currentIndex
                    Item {
                        GridLayout {
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            columns: 2; columnSpacing: 18; rowSpacing: 14
                            Label { text: "快捷键"; color: "#5e6879" }
                            TextField { Layout.fillWidth: true; text: controller.config.shortcut; onEditingFinished: controller.config.shortcut = text; placeholderText: "Super+Shift+Q" }
                            Label { text: "默认动作"; color: "#5e6879" }
                            ComboBox {
                                Layout.fillWidth: true
                                property var actionKeys: ["translate", "extract", "screenshot"]
                                model: ["翻译", "提取文字", "仅截图"]
                                currentIndex: Math.max(0, actionKeys.indexOf(controller.config.defaultAction))
                                onActivated: controller.config.defaultAction = actionKeys[currentIndex]
                            }
                            Label { text: "目标语言"; color: "#5e6879" }
                            ComboBox {
                                Layout.fillWidth: true
                                property var languageKeys: ["zh-Hans", "en", "ja", "ko"]
                                model: ["简体中文", "English", "日本語", "한국어"]
                                currentIndex: languageKeys.indexOf(controller.config.targetLanguage)
                                onActivated: controller.config.targetLanguage = languageKeys[currentIndex]
                            }
                            Label { text: "采集屏幕"; color: "#5e6879" }
                            ComboBox {
                                Layout.fillWidth: true
                                // The first entry is "follow the window", stored as -1,
                                // so the list is one ahead of the saved index.
                                model: ["跟随主窗口所在屏幕"].concat(controller.screens)
                                currentIndex: controller.config.screenIndex + 1
                                onActivated: controller.config.screenIndex = currentIndex - 1
                            }
                            Label { visible: Qt.platform.os !== "windows"; text: "登录时启动"; color: "#5e6879" }
                            Switch { visible: Qt.platform.os !== "windows"; checked: controller.config.autoStart; onToggled: controller.config.autoStart = checked }
                        }
                    }
                    Item {
                        GridLayout {
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            columns: 2; columnSpacing: 18; rowSpacing: 14
                            Label { text: "翻译源"; color: "#5e6879" }
                            ComboBox {
                                Layout.fillWidth: true
                                property var providerKeys: ["offline", "openai"]
                                model: ["离线模型", "OpenAI 兼容 API"]
                                currentIndex: providerKeys.indexOf(controller.config.provider)
                                onActivated: controller.config.provider = providerKeys[currentIndex]
                            }
                            Label { text: "兼容 API 地址"; color: "#5e6879"; visible: controller.config.provider === "openai" }
                            TextField { Layout.fillWidth: true; visible: controller.config.provider === "openai"; text: controller.config.apiBaseUrl; onEditingFinished: controller.config.apiBaseUrl = text }
                            Label { text: "模型"; color: "#5e6879"; visible: controller.config.provider === "openai" }
                            TextField { Layout.fillWidth: true; visible: controller.config.provider === "openai"; text: controller.config.apiModel; onEditingFinished: controller.config.apiModel = text }
                            Label { text: "API 密钥"; color: "#5e6879"; visible: controller.config.provider === "openai" }
                            TextField { Layout.fillWidth: true; visible: controller.config.provider === "openai"; echoMode: TextInput.Password; text: controller.config.apiKey; onEditingFinished: controller.config.apiKey = text; placeholderText: "可留空，使用 ALTRANS_API_KEY" }
                            Item { visible: controller.config.provider === "openai" }
                            Button { text: "测试连接"; visible: controller.config.provider === "openai"; onClicked: controller.testApiConnection() }
                            Label { text: "视觉能力"; color: "#5e6879"; visible: controller.config.provider === "openai" }
                            Switch { checked: controller.config.apiVision; visible: controller.config.provider === "openai"; onToggled: controller.config.apiVision = checked }
                            Label { text: "目标语言"; color: "#5e6879" }
                            Label { text: controller.config.targetLanguage; color: "#202633" }
                        }
                    }
                    Item {
                        ColumnLayout {
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            spacing: 10
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 4
                                    Label { text: "保留最近使用的模型"; font.bold: true; color: "#202633" }
                                    Label {
                                        Layout.fillWidth: true
                                        wrapMode: Text.Wrap
                                        text: "加快连续翻译。首次翻译时加载，这里决定什么时候把模型从内存里放掉。"
                                        color: "#526478"
                                    }
                                }
                                ComboBox {
                                    id: modelIdleChoice
                                    property var values: [0, 5, 15, 30, 60, -1]
                                    Layout.preferredWidth: 150
                                    Accessible.name: "空闲释放模型"
                                    model: ["不释放", "5 分钟", "15 分钟", "30 分钟", "60 分钟", "立即释放"]
                                    currentIndex: values.indexOf(controller.config.modelIdleMinutes)
                                    onActivated: controller.config.modelIdleMinutes = values[currentIndex]
                                }
                            }
                            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: "#d7e0e9" }
                            Label { text: "中英离线翻译包"; font.bold: true; color: "#202633" }
                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                text: controller.modelInstalled
                                    ? "模型文件已安装（共 302 MiB）。备齐本地 OCR 与推理依赖后可断网使用。"
                                    : "首次使用需安装中英模型（共 302 MiB）和本地 OCR / 推理依赖。下载中断后可以从已下载的部分继续。"
                                color: "#687386"
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                visible: !controller.modelInstalled && (controller.modelBusy || controller.modelProgress > 0)
                                ProgressBar { Layout.fillWidth: true; value: controller.modelProgress / 100 }
                                Label {
                                    Layout.fillWidth: true
                                    text: controller.modelDetail
                                    color: "#526478"
                                    font.pixelSize: 12
                                }
                            }
                            RowLayout { Layout.fillWidth: true
                                Button {
                                    text: controller.modelBusy ? "取消下载"
                                        : controller.modelInstalled ? "移除模型"
                                        : controller.modelPartial ? "继续下载" : "下载模型"
                                    enabled: !controller.modelInstalled || controller.modelBusy
                                    onClicked: controller.modelBusy ? controller.cancelOfflineModelDownload() : controller.installOfflineModel()
                                }
                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    text: controller.modelBusy ? "取消后已下载的部分会保留"
                                        : !controller.modelInstalled && controller.modelPartial ? "已保留 " + controller.modelPartialText + "，点“继续下载”接着下"
                                        : "模型文件遵循各自上游许可"
                                    color: "#96a0af"
                                    font.pixelSize: 12
                                }
                            }
                        }
                    }
                }
                RowLayout { Layout.fillWidth: true; Layout.alignment: Qt.AlignBottom
                    Label { Layout.fillWidth: true; text: controller.statusText; color: "#687386"; elide: Text.ElideRight }
                    Label { text: Qt.platform.os === "windows" ? "使用快捷键时请保持应用运行" : "后台快捷键由 GNOME 权限管理"; color: "#96a0af"; font.pixelSize: 12 }
                }
            }
        }
    }

    Component {
        id: overlayComponent
        SelectionOverlay { controller: root.appController }
    }

    Window {
        id: clipboardWindow
        objectName: "clipboardTranslationWindow"
        transientParent: null
        visible: controller.clipboardMode
        width: 600
        height: 520
        minimumWidth: 365
        minimumHeight: 400
        title: "Alt-Trans 剪贴板翻译"
        property string feedback: ""
        onActiveChanged: if (active) Qt.callLater(function() { controller.readClipboard() })
        onClosing: controller.cancelSession()
        onVisibleChanged: if (!visible) feedback = ""
        Timer { id: clipboardFeedbackTimer; interval: 2600; onTriggered: clipboardWindow.feedback = "" }
        Shortcut { sequence: "Escape"; enabled: clipboardWindow.visible; onActivated: controller.cancelSession() }
        Loader {
            id: clipboardContent
            anchors.fill: parent
            active: controller.clipboardMode
            sourceComponent: Component { SelectionOverlay { controller: root.appController; clipboard: true } }
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 10
            text: clipboardWindow.feedback
            visible: text.length > 0
            color: "#182535"
            padding: 8
            background: Rectangle { color: "#edf2f8"; radius: 6; border.color: "#d7e0e9" }
        }
    }

    Window {
        id: snapshotWindow
        transientParent: null
        visible: false
        width: 720; height: 480; title: "Alt-Trans 截图"; color: "#111318"
        flags: Qt.Window | Qt.WindowStaysOnTopHint
        property real snapshotZoom: 1.0
        property string feedback: ""
        Timer { id: snapshotFeedbackTimer; interval: 2600; onTriggered: snapshotWindow.feedback = "" }
        Shortcut { sequence: "Escape"; enabled: snapshotWindow.visible; onActivated: snapshotWindow.close() }
        Image {
            id: snapshotImage
            anchors.fill: parent
            anchors.margins: 12
            fillMode: Image.PreserveAspectFit
            scale: snapshotWindow.snapshotZoom
            transformOrigin: Item.Center
        }
        Rectangle {
            id: snapshotToolbar
            anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: 12
            width: toolbarRow.implicitWidth + 20; height: 48; radius: 10; color: "#dd111827"; z: 2
            Row {
                id: toolbarRow
                anchors.centerIn: parent
                spacing: 8
                Slider { width: 120; from: 0.5; to: 3.0; value: snapshotWindow.snapshotZoom; onValueChanged: snapshotWindow.snapshotZoom = value }
                Button { text: "复制截图"; onClicked: controller.copySnapshot() }
                Button { text: "保存原图"; onClicked: controller.saveSnapshot() }
                Button { text: "关闭"; onClicked: snapshotWindow.close() }
                Label { visible: text.length > 0; text: snapshotWindow.feedback; color: "white" }
            }
        }
    }
}
