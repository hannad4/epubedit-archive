import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A flat Omarchy-style button: secondary buttons sit on a faint tint, primary
// ones on the accent, and focus shows the accent. Corners follow Hyprland.
Button {
    id: root

    property bool primary: false
    property bool small: false

    implicitHeight: small ? 30 : 34
    leftPadding: small ? 10 : 14
    rightPadding: small ? 10 : 14
    topPadding: 0
    bottomPadding: 0
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.4
    Material.roundedScale: theme.radius

    background: Rectangle {
        implicitHeight: root.small ? 30 : 34
        implicitWidth: Math.max(32, caption.implicitWidth + root.leftPadding + root.rightPadding)
        radius: Math.min(4, theme.radius)
        color: root.primary
            ? (root.down ? Qt.darker(theme.accent, 1.2)
               : root.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent)
            : Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b,
                      root.down ? 0.14 : root.hovered ? 0.09 : 0.05)
        border.width: root.activeFocus ? 1 : 0
        border.color: root.primary ? theme.accentForeground : theme.accent
    }

    contentItem: Label {
        id: caption
        text: root.text
        font.pixelSize: root.small ? 12 : 13
        font.weight: Font.DemiBold
        color: root.primary ? theme.accentForeground : theme.foreground
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    HoverHandler {
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }
}
