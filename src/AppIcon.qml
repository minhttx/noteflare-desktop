import QtQuick

// A small set of line icons drawn in the theme's own colours. Keeping them in
// QML means they stay crisp at any size and follow light/dark switches without
// shipping separate image assets for each accent.
Canvas {
    id: root
    property string name: "notes"
    property color color: theme.muted
    property real stroke: 1.7
    // Only the back chevron needs mirroring, for right-to-left layouts.
    property bool mirrored: false
    implicitWidth: 18
    implicitHeight: 18

    onNameChanged: requestPaint()
    onColorChanged: requestPaint()
    onMirroredChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    Component.onCompleted: requestPaint()

    function outline(ctx, x, y, w, h, r) {
        ctx.beginPath()
        ctx.moveTo(x + r, y)
        ctx.lineTo(x + w - r, y)
        ctx.quadraticCurveTo(x + w, y, x + w, y + r)
        ctx.lineTo(x + w, y + h - r)
        ctx.quadraticCurveTo(x + w, y + h, x + w - r, y + h)
        ctx.lineTo(x + r, y + h)
        ctx.quadraticCurveTo(x, y + h, x, y + h - r)
        ctx.lineTo(x, y + r)
        ctx.quadraticCurveTo(x, y, x + r, y)
        ctx.closePath()
        ctx.stroke()
    }

    onPaint: {
        const ctx = getContext("2d")
        ctx.save()
        ctx.setTransform(1, 0, 0, 1, 0, 0)
        ctx.clearRect(0, 0, width, height)

        const side = Math.min(width, height)
        if (side <= 0) {
            ctx.restore()
            return
        }
        const scale = side / 24
        ctx.translate((width - side) / 2, (height - side) / 2)
        ctx.scale(scale, scale)
        if (root.mirrored) {
            ctx.translate(24, 0)
            ctx.scale(-1, 1)
        }
        ctx.strokeStyle = root.color
        ctx.fillStyle = root.color
        ctx.lineWidth = root.stroke
        ctx.lineCap = "round"
        ctx.lineJoin = "round"

        if (root.name === "notes") {
            outline(ctx, 5.5, 3, 13, 18, 2.5)
            ctx.beginPath()
            ctx.moveTo(8.5, 9)
            ctx.lineTo(15.5, 9)
            ctx.moveTo(8.5, 13)
            ctx.lineTo(15.5, 13)
            ctx.moveTo(8.5, 17)
            ctx.lineTo(13, 17)
            ctx.stroke()
        } else if (root.name === "archive") {
            outline(ctx, 3.5, 4, 17, 4.5, 1.5)
            ctx.beginPath()
            ctx.moveTo(5.5, 8.5)
            ctx.lineTo(5.5, 19)
            ctx.lineTo(18.5, 19)
            ctx.lineTo(18.5, 8.5)
            ctx.moveTo(9.5, 12)
            ctx.lineTo(14.5, 12)
            ctx.stroke()
        } else if (root.name === "trash") {
            ctx.beginPath()
            ctx.moveTo(4, 7)
            ctx.lineTo(20, 7)
            ctx.moveTo(9.5, 4.5)
            ctx.lineTo(14.5, 4.5)
            ctx.moveTo(6.5, 7)
            ctx.lineTo(7.5, 20.5)
            ctx.lineTo(16.5, 20.5)
            ctx.lineTo(17.5, 7)
            ctx.moveTo(10, 11)
            ctx.lineTo(10, 17)
            ctx.moveTo(14, 11)
            ctx.lineTo(14, 17)
            ctx.stroke()
        } else if (root.name === "menu") {
            for (const x of [6.5, 12, 17.5]) {
                ctx.beginPath()
                ctx.arc(x, 12, 1.6, 0, Math.PI * 2)
                ctx.fill()
            }
        } else if (root.name === "back") {
            ctx.beginPath()
            ctx.moveTo(15, 5)
            ctx.lineTo(8, 12)
            ctx.lineTo(15, 19)
            ctx.stroke()
        } else if (root.name === "pin") {
            outline(ctx, 8, 3, 8, 6.5, 1.5)
            ctx.beginPath()
            ctx.moveTo(9, 9.5)
            ctx.lineTo(7.5, 13)
            ctx.lineTo(16.5, 13)
            ctx.lineTo(15, 9.5)
            ctx.moveTo(12, 13)
            ctx.lineTo(12, 20)
            ctx.stroke()
        } else if (root.name === "save") {
            outline(ctx, 4, 4, 16, 16, 2)
            ctx.beginPath()
            ctx.moveTo(8, 4)
            ctx.lineTo(8, 9)
            ctx.lineTo(16, 9)
            ctx.lineTo(16, 4)
            ctx.moveTo(7, 20)
            ctx.lineTo(7, 14)
            ctx.lineTo(17, 14)
            ctx.lineTo(17, 20)
            ctx.stroke()
        } else if (root.name === "edit") {
            ctx.beginPath()
            ctx.moveTo(4, 20)
            ctx.lineTo(5, 16)
            ctx.lineTo(15.5, 5.5)
            ctx.lineTo(18.5, 8.5)
            ctx.lineTo(8, 19)
            ctx.closePath()
            ctx.stroke()
            ctx.beginPath()
            ctx.moveTo(13.5, 7.5)
            ctx.lineTo(16.5, 10.5)
            ctx.stroke()
        } else if (root.name === "preview") {
            ctx.beginPath()
            ctx.moveTo(2.5, 12)
            ctx.bezierCurveTo(5.5, 6.5, 18.5, 6.5, 21.5, 12)
            ctx.bezierCurveTo(18.5, 17.5, 5.5, 17.5, 2.5, 12)
            ctx.stroke()
            ctx.beginPath()
            ctx.arc(12, 12, 3, 0, Math.PI * 2)
            ctx.stroke()
        } else if (root.name === "link") {
            ctx.save()
            ctx.translate(12, 12)
            ctx.rotate(-Math.PI / 4)
            ctx.beginPath()
            ctx.ellipse(-3, 0, 5, 3.2, 0, 0, Math.PI * 2)
            ctx.stroke()
            ctx.beginPath()
            ctx.ellipse(3, 0, 5, 3.2, 0, 0, Math.PI * 2)
            ctx.stroke()
            ctx.restore()
        } else if (root.name === "attach") {
            // A paperclip: three nested U-turns, like the familiar clip.
            ctx.beginPath()
            ctx.moveTo(21.44, 11.05)
            ctx.lineTo(12.25, 20.24)
            ctx.arc(8.005, 15.995, 6, Math.PI * 0.25, Math.PI * 1.25, false)
            ctx.lineTo(12.95, 2.56)
            ctx.arc(15.78, 5.39, 4, Math.PI * 1.25, Math.PI * 0.25, false)
            ctx.lineTo(9.41, 17.41)
            ctx.arc(7.995, 15.995, 2, Math.PI * 0.25, Math.PI * 1.25, false)
            ctx.lineTo(15.07, 6.1)
            ctx.stroke()
        } else if (root.name === "restore") {
            const start = -Math.PI * 0.35
            const end = Math.PI * 1.35
            ctx.beginPath()
            ctx.arc(12, 12, 6.5, start, end, false)
            ctx.stroke()
            const tipX = 12 + 6.5 * Math.cos(start)
            const tipY = 12 + 6.5 * Math.sin(start)
            const back = start + Math.PI * 1.5
            ctx.beginPath()
            ctx.moveTo(tipX + 3 * Math.cos(back - 0.55), tipY + 3 * Math.sin(back - 0.55))
            ctx.lineTo(tipX, tipY)
            ctx.lineTo(tipX + 3 * Math.cos(back + 0.55), tipY + 3 * Math.sin(back + 0.55))
            ctx.stroke()
        } else if (root.name === "delete") {
            ctx.beginPath()
            ctx.moveTo(4, 7)
            ctx.lineTo(20, 7)
            ctx.moveTo(9.5, 4.5)
            ctx.lineTo(14.5, 4.5)
            ctx.moveTo(6.5, 7)
            ctx.lineTo(7.5, 20.5)
            ctx.lineTo(16.5, 20.5)
            ctx.lineTo(17.5, 7)
            ctx.stroke()
            ctx.beginPath()
            ctx.moveTo(9.5, 11.5)
            ctx.lineTo(14.5, 16.5)
            ctx.moveTo(14.5, 11.5)
            ctx.lineTo(9.5, 16.5)
            ctx.stroke()
        } else if (root.name === "plus") {
            ctx.lineWidth = root.stroke + 0.5
            ctx.beginPath()
            ctx.moveTo(12, 5)
            ctx.lineTo(12, 19)
            ctx.moveTo(5, 12)
            ctx.lineTo(19, 12)
            ctx.stroke()
        }
        ctx.restore()
    }
}
