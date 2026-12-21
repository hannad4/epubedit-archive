import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A single-line field with its label above it. The text property is bound to
// the backend value; editing finishes when Return is pressed or focus leaves.
// The hint is a plain label behind the field: Material's own TextField floats
// placeholderText as a second label, which overlaps a form laid out this way.
ColumnLayout {
    id: root

    property alias text: field.text
    property string label
    property string placeholderText
    readonly property alias field: field

    signal committed(string value)

    spacing: label.length > 0 ? 4 : 0

    Label {
        visible: root.label.length > 0
        text: root.label
        color: theme.foreground
        opacity: 0.65
        font.pixelSize: 12
    }

    TextField {
        id: field
        objectName: root.objectName.length > 0 ? root.objectName + "Input" : ""
        Layout.fillWidth: true
        Layout.preferredHeight: 36
        Layout.minimumWidth: 36
        color: theme.foreground
        selectionColor: theme.accent
        selectedTextColor: theme.accentForeground
        selectByMouse: true
        hoverEnabled: true
        verticalAlignment: TextInput.AlignVCenter
        font.pixelSize: 13
        leftPadding: 10
        rightPadding: 10
        topPadding: 0
        bottomPadding: 0
        Material.roundedScale: theme.radius

        background: Rectangle {
            color: theme.colors.dark_background || theme.background
            radius: Math.min(4, theme.radius)
            border.width: field.activeFocus ? 1 : 0
            border.color: theme.accent

            Label {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                visible: field.text.length === 0
                text: root.placeholderText
                color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.38)
                font.pixelSize: 13
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }

        onEditingFinished: root.committed(field.text)
    }
}
