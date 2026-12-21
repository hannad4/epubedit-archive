import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A wrapping multi-line field. TextArea has no editingFinished signal, so the
// value commits when focus leaves it (or when the window commits all fields).
// The hint is a plain label behind the field, never Material's floating one.
ColumnLayout {
    id: root

    property alias text: area.text
    property string label
    property string placeholderText
    readonly property alias area: area

    signal committed(string value)

    spacing: label.length > 0 ? 4 : 0

    Label {
        visible: root.label.length > 0
        text: root.label
        color: theme.foreground
        opacity: 0.65
        font.pixelSize: 12
    }

    TextArea {
        id: area
        objectName: root.objectName.length > 0 ? root.objectName + "Input" : ""
        Layout.fillWidth: true
        Layout.preferredHeight: 108
        Layout.minimumHeight: 80
        color: theme.foreground
        selectionColor: theme.accent
        selectedTextColor: theme.accentForeground
        selectByMouse: true
        hoverEnabled: true
        wrapMode: TextEdit.Wrap
        font.pixelSize: 13
        padding: 10
        Material.roundedScale: theme.radius

        background: Rectangle {
            color: theme.colors.dark_background || theme.background
            radius: Math.min(4, theme.radius)
            border.width: area.activeFocus ? 1 : 0
            border.color: theme.accent

            Label {
                anchors.fill: parent
                anchors.margins: 10
                visible: area.text.length === 0
                text: root.placeholderText
                color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.38)
                font.pixelSize: 13
                verticalAlignment: Text.AlignTop
                wrapMode: Text.Wrap
            }
        }

        onActiveFocusChanged: {
            if (!activeFocus)
                root.committed(area.text)
        }
    }
}
