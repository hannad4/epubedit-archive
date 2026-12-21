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

    spacing: label.length > 0 ? 6 : 0

    Label {
        visible: root.label.length > 0
        text: root.label
        color: theme.colors.light_foreground || theme.foreground
        font.pixelSize: 12
    }

    TextArea {
        id: area
        objectName: root.objectName.length > 0 ? root.objectName + "Input" : ""
        Layout.fillWidth: true
        Layout.preferredHeight: 128
        Layout.minimumHeight: 96
        color: theme.foreground
        selectionColor: theme.accent
        selectedTextColor: theme.accentForeground
        selectByMouse: true
        hoverEnabled: true
        wrapMode: TextEdit.Wrap
        font.pixelSize: 14
        padding: 12
        Material.roundedScale: theme.radius

        background: Rectangle {
            color: theme.colors.darker_background || theme.background
            radius: Math.min(4, theme.radius)
            border.width: 1
            border.color: area.activeFocus ? theme.accent
                        : area.hovered ? (theme.colors.muted || theme.foreground)
                        : (theme.colors.selection || theme.foreground)

            Label {
                anchors.fill: parent
                anchors.margins: 12
                visible: area.text.length === 0
                text: root.placeholderText
                color: theme.colors.muted || theme.foreground
                font.pixelSize: 14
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
