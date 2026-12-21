import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A small themed button. Primary buttons use the accent and pick a readable
// caption; all buttons keep the desktop's corner style.
Button {
    id: root

    property bool primary: false
    property bool small: false

    implicitHeight: small ? 30 : 38
    leftPadding: small ? 10 : 16
    rightPadding: small ? 10 : 16
    topPadding: 0
    bottomPadding: 0
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Material.roundedScale: theme.radius

    background: Rectangle {
        implicitHeight: root.small ? 30 : 38
        implicitWidth: Math.max(34, caption.implicitWidth + root.leftPadding + root.rightPadding)
        radius: Math.min(4, theme.radius)
        opacity: root.enabled ? 1 : 0.55
        color: {
            if (!root.enabled)
                return theme.colors.selection || theme.background
            if (root.primary)
                return root.down ? Qt.darker(theme.accent, 1.18)
                     : root.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent
            return root.down ? theme.colors.selection || theme.background
                 : root.hovered ? (theme.colors.lighter_background || theme.background) : "transparent"
        }
        border.width: root.primary ? 0 : 1
        border.color: root.activeFocus ? theme.accent
                    : root.hovered ? (theme.colors.muted || theme.foreground)
                    : (theme.colors.selection || theme.foreground)
    }

    contentItem: Label {
        id: caption
        text: root.text
        font.pixelSize: root.small ? 12 : 13
        font.bold: root.primary
        color: root.primary ? theme.accentForeground
             : root.enabled ? theme.foreground
             : (theme.colors.muted || theme.foreground)
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    HoverHandler {
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }
}
