import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1120
    height: 780
    minimumWidth: 860
    minimumHeight: 640
    visible: true
    title: backend.hasBook ? qsTr("%1 — EPUB Edit").arg(backend.fileName) : qsTr("EPUB Edit")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    property string pendingAction: ""
    property string pendingPath: ""
    property bool allowClose: false

    function commitFields() {
        win.contentItem.forceActiveFocus()
    }

    function requestOpen() {
        commitFields()
        if (backend.dirty) {
            pendingAction = "open"
            pendingPath = ""
            discardDialog.open()
        } else {
            backend.chooseFile()
        }
    }

    function requestLoad(path) {
        commitFields()
        if (backend.dirty) {
            pendingAction = "open"
            pendingPath = path
            discardDialog.open()
        } else {
            backend.loadFile(path)
        }
    }

    function requestSave() {
        commitFields()
        if (backend.hasBook && backend.dirty && !backend.busy)
            backend.saveCopyDialog()
    }

    function requestQuit() {
        commitFields()
        if (backend.dirty) {
            pendingAction = "quit"
            pendingPath = ""
            discardDialog.open()
        } else {
            Qt.quit()
        }
    }

    function doUndo() {
        commitFields()
        backend.undo()
    }

    function doRedo() {
        commitFields()
        backend.redo()
    }

    onClosing: function(close) {
        commitFields()
        if (backend.dirty && !win.allowClose) {
            close.accepted = false
            pendingAction = "quit"
            pendingPath = ""
            discardDialog.open()
        }
    }

    Shortcut { sequence: "Ctrl+O"; onActivated: win.requestOpen() }
    Shortcut { sequence: "Ctrl+S"; onActivated: win.requestSave() }
    Shortcut { sequences: [StandardKey.Undo]; onActivated: win.doUndo() }
    Shortcut { sequences: [StandardKey.Redo]; onActivated: win.doRedo() }
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.requestQuit() }
    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Header -----------------------------------------------------------------
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 64
                color: theme.colors.dark_background || theme.background

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: theme.colors.selection || theme.foreground
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    spacing: 8

                    Image {
                        source: "qrc:/epubedit.svg"
                        Layout.preferredWidth: 30
                        Layout.preferredHeight: 30
                        sourceSize: Qt.size(60, 60)
                        smooth: true
                        fillMode: Image.PreserveAspectFit
                    }

                    Label {
                        text: qsTr("EPUB Edit")
                        color: theme.foreground
                        font.pixelSize: 17
                        font.bold: true
                    }

                    Rectangle {
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: 24
                        Layout.leftMargin: 4
                        Layout.rightMargin: 4
                        color: theme.colors.selection || theme.foreground
                    }

                    Label {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 80
                        text: backend.hasBook ? backend.fileName : qsTr("No book open")
                        color: backend.hasBook ? theme.foreground : (theme.colors.muted || theme.foreground)
                        font.pixelSize: 13
                        elide: Text.ElideMiddle
                    }

                    Rectangle {
                        objectName: "dirtyBadge"
                        visible: backend.dirty
                        Layout.preferredHeight: 24
                        Layout.preferredWidth: dirtyLabel.implicitWidth + 16
                        radius: Math.min(4, theme.radius)
                        color: theme.colors.selection || theme.background

                        Label {
                            id: dirtyLabel
                            anchors.centerIn: parent
                            text: qsTr("Unsaved changes")
                            color: theme.colors.yellow || theme.accent
                            font.pixelSize: 11
                        }
                    }

                    AppButton {
                        objectName: "undoButton"
                        text: qsTr("Undo")
                        small: true
                        enabled: backend.canUndo && !backend.busy
                        onClicked: win.doUndo()
                    }

                    AppButton {
                        objectName: "redoButton"
                        text: qsTr("Redo")
                        small: true
                        enabled: backend.canRedo && !backend.busy
                        onClicked: win.doRedo()
                    }

                    AppButton {
                        objectName: "helpButton"
                        text: "?"
                        small: true
                        Accessible.name: qsTr("Keyboard shortcuts")
                        onClicked: help.opened ? help.close() : help.open()
                    }

                    AppButton {
                        objectName: "openButton"
                        text: qsTr("Open")
                        enabled: !backend.busy
                        onClicked: win.requestOpen()
                    }

                    AppButton {
                        objectName: "saveButton"
                        text: qsTr("Save copy")
                        primary: true
                        enabled: backend.hasBook && backend.dirty && !backend.busy
                        onClicked: win.requestSave()
                    }
                }
            }

            // Body -------------------------------------------------------------------
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                StackLayout {
                    anchors.fill: parent
                    currentIndex: backend.hasBook ? 1 : 0

                    // Empty state
                    Item {
                        objectName: "emptyState"
                        ColumnLayout {
                            anchors.centerIn: parent
                            width: Math.min(parent.width - 64, 520)
                            spacing: 14

                            Image {
                                source: "qrc:/epubedit.svg"
                                Layout.alignment: Qt.AlignHCenter
                                Layout.preferredWidth: 96
                                Layout.preferredHeight: 96
                                sourceSize: Qt.size(192, 192)
                                smooth: true
                                fillMode: Image.PreserveAspectFit
                            }

                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: qsTr("Edit the metadata inside an EPUB")
                                color: theme.foreground
                                font.pixelSize: 26
                                font.bold: true
                                wrapMode: Text.Wrap
                            }

                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: qsTr("Change the title, authors, series, description, cover, and more. EPUB Edit writes a new copy and leaves your original book untouched.")
                                color: theme.colors.light_foreground || theme.foreground
                                font.pixelSize: 14
                                lineHeight: 1.25
                                wrapMode: Text.Wrap
                            }

                            AppButton {
                                objectName: "emptyOpenButton"
                                Layout.alignment: Qt.AlignHCenter
                                Layout.topMargin: 8
                                text: qsTr("Open an EPUB")
                                primary: true
                                onClicked: win.requestOpen()
                            }

                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: qsTr("You can also drop an .epub file on this window.")
                                color: theme.colors.muted || theme.foreground
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                            }
                        }
                    }

                    // Editor
                    Item {
                        objectName: "editor"
                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 24
                            spacing: 24

                            ScrollView {
                                id: scroll
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                contentWidth: availableWidth - 12
                                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                                ColumnLayout {
                                    width: scroll.availableWidth - 12
                                    spacing: 16

                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Book")
                                        color: theme.foreground
                                        font.pixelSize: 20
                                        font.bold: true
                                    }

                                    LabeledField {
                                        id: titleField
                                        objectName: "titleField"
                                        Layout.fillWidth: true
                                        label: qsTr("Title")
                                        placeholderText: qsTr("Book title")
                                        text: backend.title
                                        onCommitted: backend.setTitle(text)
                                    }

                                    LabeledField {
                                        id: titleSortField
                                        objectName: "titleSortField"
                                        Layout.fillWidth: true
                                        label: qsTr("Title sort")
                                        placeholderText: qsTr("Last, First or the title without leading articles")
                                        text: backend.titleSort
                                        onCommitted: backend.setTitleSort(text)
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Layout.topMargin: 4
                                        spacing: 8

                                        Label {
                                            Layout.fillWidth: true
                                            text: qsTr("Authors")
                                            color: theme.colors.light_foreground || theme.foreground
                                            font.pixelSize: 14
                                            font.bold: true
                                        }

                                        AppButton {
                                            objectName: "addCreatorButton"
                                            text: qsTr("Add author")
                                            small: true
                                            enabled: !backend.busy
                                            onClicked: backend.addCreator()
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        visible: backend.creators.length > 0
                                        spacing: 8

                                        Label {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 140
                                            text: qsTr("Name")
                                            color: theme.colors.muted || theme.foreground
                                            font.pixelSize: 11
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 110
                                            text: qsTr("File as")
                                            color: theme.colors.muted || theme.foreground
                                            font.pixelSize: 11
                                        }
                                        Label {
                                            Layout.preferredWidth: 78
                                            text: qsTr("Role")
                                            color: theme.colors.muted || theme.foreground
                                            font.pixelSize: 11
                                        }
                                        Item { Layout.preferredWidth: 86; Layout.preferredHeight: 1 }
                                    }

                                    Repeater {
                                        id: creatorsRepeater
                                        objectName: "creatorsRepeater"
                                        model: backend.creators

                                        delegate: RowLayout {
                                            required property var modelData
                                            required property int index
                                            Layout.fillWidth: true
                                            spacing: 8

                                            LabeledField {
                                                objectName: "creatorName" + index
                                                Layout.fillWidth: true
                                                Layout.minimumWidth: 140
                                                text: modelData.name
                                                placeholderText: qsTr("Name")
                                                onCommitted: backend.setCreatorField(index, "name", text)
                                            }

                                            LabeledField {
                                                objectName: "creatorFileAs" + index
                                                Layout.fillWidth: true
                                                Layout.minimumWidth: 110
                                                text: modelData.fileAs
                                                placeholderText: qsTr("Last, First")
                                                onCommitted: backend.setCreatorField(index, "fileAs", text)
                                            }

                                            LabeledField {
                                                objectName: "creatorRole" + index
                                                Layout.preferredWidth: 78
                                                Layout.maximumWidth: 78
                                                text: modelData.role
                                                placeholderText: "aut"
                                                onCommitted: backend.setCreatorField(index, "role", text)
                                            }

                                            AppButton {
                                                objectName: "removeCreator" + index
                                                Layout.preferredWidth: 86
                                                Layout.preferredHeight: 40
                                                text: qsTr("Remove")
                                                enabled: !backend.busy
                                                onClicked: backend.removeCreator(index)
                                            }
                                        }
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        visible: backend.creators.length === 0
                                        text: qsTr("No authors listed.")
                                        color: theme.colors.muted || theme.foreground
                                        font.pixelSize: 12
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Role uses MARC codes: aut for author, edt for editor, trl for translator.")
                                        color: theme.colors.muted || theme.foreground
                                        font.pixelSize: 11
                                        wrapMode: Text.Wrap
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 1
                                        Layout.topMargin: 4
                                        color: theme.colors.selection || theme.foreground
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Publication")
                                        color: theme.foreground
                                        font.pixelSize: 16
                                        font.bold: true
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 12

                                        LabeledField {
                                            objectName: "publisherField"
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 240
                                            label: qsTr("Publisher")
                                            placeholderText: qsTr("Publisher name")
                                            text: backend.publisher
                                            onCommitted: backend.setPublisher(text)
                                        }

                                        LabeledField {
                                            objectName: "dateField"
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 130
                                            label: qsTr("Date")
                                            placeholderText: "2026"
                                            text: backend.date
                                            onCommitted: backend.setDate(text)
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 12

                                        LabeledField {
                                            objectName: "languageField"
                                            Layout.preferredWidth: 110
                                            label: qsTr("Language")
                                            placeholderText: "en"
                                            text: backend.language
                                            onCommitted: backend.setLanguage(text)
                                        }

                                        LabeledField {
                                            objectName: "seriesField"
                                            Layout.fillWidth: true
                                            label: qsTr("Series")
                                            placeholderText: qsTr("Series name")
                                            text: backend.series
                                            onCommitted: backend.setSeries(text)
                                        }

                                        LabeledField {
                                            objectName: "seriesIndexField"
                                            Layout.preferredWidth: 112
                                            label: qsTr("Series index")
                                            placeholderText: "1"
                                            text: backend.seriesIndex
                                            onCommitted: backend.setSeriesIndex(text)
                                        }
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 1
                                        Layout.topMargin: 4
                                        color: theme.colors.selection || theme.foreground
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Description")
                                        color: theme.foreground
                                        font.pixelSize: 16
                                        font.bold: true
                                    }

                                    LabeledTextArea {
                                        id: descriptionField
                                        objectName: "descriptionField"
                                        Layout.fillWidth: true
                                        text: backend.description
                                        placeholderText: qsTr("What is this book about?")
                                        onCommitted: backend.setDescription(text)
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 1
                                        Layout.topMargin: 4
                                        color: theme.colors.selection || theme.foreground
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Details")
                                        color: theme.foreground
                                        font.pixelSize: 16
                                        font.bold: true
                                    }

                                    LabeledField {
                                        objectName: "subjectsField"
                                        Layout.fillWidth: true
                                        label: qsTr("Subjects")
                                        placeholderText: qsTr("Fantasy, Adventure")
                                        text: backend.subjectsText
                                        onCommitted: backend.setSubjectsText(text)
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 12

                                        LabeledField {
                                            objectName: "typeField"
                                            Layout.fillWidth: true
                                            label: qsTr("Type")
                                            placeholderText: qsTr("Text")
                                            text: backend.type
                                            onCommitted: backend.setType(text)
                                        }

                                        LabeledField {
                                            objectName: "formatField"
                                            Layout.fillWidth: true
                                            label: qsTr("Format")
                                            placeholderText: "application/epub+zip"
                                            text: backend.format
                                            onCommitted: backend.setFormat(text)
                                        }
                                    }

                                    LabeledField {
                                        objectName: "identifierField"
                                        Layout.fillWidth: true
                                        label: qsTr("Identifier")
                                        placeholderText: qsTr("urn:uuid:… or ISBN")
                                        text: backend.identifier
                                        onCommitted: backend.setIdentifier(text)
                                    }

                                    LabeledField {
                                        objectName: "sourceField"
                                        Layout.fillWidth: true
                                        label: qsTr("Source")
                                        placeholderText: qsTr("Where this edition came from")
                                        text: backend.source
                                        onCommitted: backend.setSource(text)
                                    }

                                    Item { Layout.preferredHeight: 8 }
                                }
                            }

                            // Cover pane
                            Rectangle {
                                Layout.preferredWidth: 300
                                Layout.fillHeight: true
                                color: theme.colors.dark_background || theme.background
                                radius: theme.radius
                                border.width: 1
                                border.color: theme.colors.selection || theme.foreground

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 16
                                    spacing: 12

                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Cover")
                                        color: theme.foreground
                                        font.pixelSize: 14
                                        font.bold: true
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        Layout.minimumHeight: 180
                                        color: theme.colors.darker_background || theme.background
                                        radius: Math.min(4, theme.radius)
                                        border.width: 1
                                        border.color: theme.colors.selection || theme.foreground
                                        clip: true

                                        Image {
                                            id: coverImage
                                            objectName: "coverImage"
                                            anchors.fill: parent
                                            anchors.margins: 6
                                            source: backend.coverUrl
                                            fillMode: Image.PreserveAspectFit
                                            asynchronous: true
                                            cache: false
                                            smooth: true
                                            visible: backend.hasCover && status === Image.Ready
                                        }

                                        Label {
                                            anchors.centerIn: parent
                                            visible: !backend.hasCover
                                            text: qsTr("No cover")
                                            color: theme.colors.muted || theme.foreground
                                            font.pixelSize: 13
                                        }
                                    }

                                    AppButton {
                                        objectName: "coverButton"
                                        Layout.fillWidth: true
                                        text: backend.hasCover ? qsTr("Change image…") : qsTr("Choose image…")
                                        enabled: !backend.busy
                                        onClicked: backend.chooseCover()
                                    }

                                    AppButton {
                                        objectName: "removeCoverButton"
                                        Layout.fillWidth: true
                                        text: qsTr("Remove cover")
                                        enabled: backend.hasCover && !backend.busy
                                        onClicked: backend.removeCover()
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Changes stay in memory until you save a copy. The opened EPUB is never overwritten.")
                                        color: theme.colors.muted || theme.foreground
                                        font.pixelSize: 11
                                        lineHeight: 1.2
                                        wrapMode: Text.Wrap
                                    }
                                }
                            }
                        }
                    }
                }

                // Busy veil ----------------------------------------------------------
                Rectangle {
                    anchors.fill: parent
                    z: 20
                    visible: backend.busy
                    color: theme.background
                    opacity: 0.78

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 12

                        BusyIndicator {
                            Layout.alignment: Qt.AlignHCenter
                            running: backend.busy
                            Material.accent: theme.accent
                            Material.roundedScale: theme.radius
                        }

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Working…")
                            color: theme.foreground
                            font.pixelSize: 13
                        }
                    }
                }

                DropArea {
                    anchors.fill: parent
                    z: 30
                    onEntered: function(drag) {
                        drag.accepted = drag.hasUrls && drag.urls.some(function(url) {
                            return url.toString().toLowerCase().endsWith(".epub")
                        })
                    }
                    onDropped: function(drop) {
                        if (drop.hasUrls) {
                            for (let i = 0; i < drop.urls.length; ++i) {
                                if (drop.urls[i].toString().toLowerCase().endsWith(".epub")) {
                                    win.requestLoad(drop.urls[i].toLocalFile())
                                    break
                                }
                            }
                        }
                        drop.accept(Qt.CopyAction)
                    }
                }
            }

            // Footer -----------------------------------------------------------------
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                color: theme.colors.dark_background || theme.background

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 1
                    color: theme.colors.selection || theme.foreground
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    spacing: 12

                    Label {
                        Layout.fillWidth: true
                        text: backend.statusMessage.length > 0
                              ? backend.statusMessage
                              : backend.hasBook
                                ? qsTr("EPUB %1 • The original file is never changed").arg(backend.packageVersion)
                                : qsTr("Open an EPUB to edit its metadata")
                        color: theme.colors.muted || theme.foreground
                        font.pixelSize: 11
                        elide: Text.ElideMiddle
                    }

                    Label {
                        text: qsTr("F1: shortcuts")
                        color: theme.colors.muted || theme.foreground
                        font.pixelSize: 11
                    }
                }
            }
        }
    }

    // Help -----------------------------------------------------------------------
    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection || theme.foreground
            radius: theme.radius
        }

        contentItem: ColumnLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            implicitWidth: 430
            spacing: 12

            Label {
                text: qsTr("Keyboard shortcuts")
                color: theme.foreground
                font.pixelSize: 18
                font.bold: true
            }

            Repeater {
                model: [
                    { keys: "Ctrl+O", action: qsTr("Open an EPUB") },
                    { keys: "Ctrl+S", action: qsTr("Save a copy") },
                    { keys: "Ctrl+Z", action: qsTr("Undo the last change") },
                    { keys: "Ctrl+Shift+Z", action: qsTr("Redo the last change") },
                    { keys: "F1", action: qsTr("Show or hide these shortcuts") },
                    { keys: "Ctrl+W", action: qsTr("Close the window") },
                    { keys: "Ctrl+Q", action: qsTr("Quit") }
                ]

                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 20

                    Label {
                        Layout.preferredWidth: 104
                        text: modelData.keys
                        color: theme.accent
                        font.pixelSize: 12
                        font.bold: true
                    }

                    Label {
                        Layout.fillWidth: true
                        text: modelData.action
                        color: theme.foreground
                        font.pixelSize: 13
                        wrapMode: Text.Wrap
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.colors.selection || theme.foreground
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Save a copy always writes a new file. The EPUB you opened is never changed.")
                color: theme.colors.muted || theme.foreground
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }
    }

    // Discard confirmation ---------------------------------------------------------
    Popup {
        id: discardDialog
        objectName: "discardDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        padding: 24
        property bool confirmed: false

        function accept() {
            confirmed = true
            close()
        }

        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection || theme.foreground
            radius: theme.radius
        }

        contentItem: ColumnLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            implicitWidth: 400
            spacing: 16

            Label {
                Layout.fillWidth: true
                text: qsTr("Discard unsaved changes?")
                color: theme.foreground
                font.pixelSize: 17
                font.bold: true
                wrapMode: Text.Wrap
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Your edits have not been saved to a copy.")
                color: theme.foreground
                font.pixelSize: 14
                wrapMode: Text.Wrap
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Item { Layout.fillWidth: true }

                AppButton {
                    objectName: "discardCancelButton"
                    text: qsTr("Cancel")
                    onClicked: discardDialog.close()
                }

                AppButton {
                    objectName: "discardConfirmButton"
                    text: qsTr("Discard")
                    primary: true
                    onClicked: discardDialog.accept()
                }
            }
        }

        // Escape or a click outside counts as Cancel, which loses nothing.
        onClosed: {
            const wasConfirmed = confirmed
            confirmed = false
            const action = win.pendingAction
            const path = win.pendingPath
            win.pendingAction = ""
            win.pendingPath = ""
            if (!wasConfirmed)
                return
            if (action === "quit") {
                win.allowClose = true
                win.close()
            } else if (path.length > 0) {
                backend.loadFile(path)
            } else {
                backend.chooseFile()
            }
        }
    }

    // Error message ------------------------------------------------------------------
    Popup {
        id: errorDialog
        objectName: "errorDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        padding: 24

        background: Rectangle {
            color: theme.background
            border.color: theme.colors.red || theme.colors.selection || theme.foreground
            radius: theme.radius
        }

        contentItem: ColumnLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            implicitWidth: 440
            spacing: 16

            Label {
                Layout.fillWidth: true
                text: qsTr("Something went wrong")
                color: theme.foreground
                font.pixelSize: 17
                font.bold: true
                wrapMode: Text.Wrap
            }

            Label {
                Layout.fillWidth: true
                text: backend.errorMessage
                color: theme.foreground
                font.pixelSize: 14
                wrapMode: Text.Wrap
            }

            RowLayout {
                Layout.fillWidth: true

                Item { Layout.fillWidth: true }

                AppButton {
                    objectName: "errorOkButton"
                    text: qsTr("OK")
                    primary: true
                    onClicked: errorDialog.close()
                }
            }
        }

        onClosed: backend.dismissError()
    }

    Connections {
        target: backend
        function onErrorMessageChanged() {
            if (backend.errorMessage.length > 0) {
                if (!errorDialog.opened)
                    errorDialog.open()
            } else if (errorDialog.opened) {
                errorDialog.close()
            }
        }
    }
}
