import QtQuick
Canvas {
    id:glow
    property bool playing:true
    property color tint:Theme.screenColor
    property real intensity:Theme.glow
    property real bend:Theme.curve
    onTintChanged:requestPaint()
    onIntensityChanged:requestPaint()
    onBendChanged:requestPaint()
    onPlayingChanged:requestPaint()
    onWidthChanged:requestPaint()
    onPaint:{
        let c=getContext("2d");c.reset()
        if(width<32)return
        let y=7+bend*.29
        c.save();c.scale(width/380,1)
        let g=c.createRadialGradient(190,6,0,190,6,180)
        let tone=tint.toString()==="#fff2df"?Qt.rgba(1,.68,.33,1):tint
        const light=(playing?1:.18)*intensity/100
        g.addColorStop(0,Qt.rgba(tone.r,tone.g,tone.b,light*.44))
        g.addColorStop(.6,Qt.rgba(tone.r,tone.g,tone.b,light*.17))
        g.addColorStop(1,Qt.rgba(tone.r,tone.g,tone.b,0))
        c.beginPath();c.moveTo(14,y);c.quadraticCurveTo(190,14-y,366,y);c.lineTo(366,58);c.lineTo(14,58);c.closePath();c.clip()
        c.scale(1,.3);c.fillStyle=g;c.fillRect(0,0,380,200);c.restore()
        c.beginPath();c.lineWidth=3;c.lineCap="round";c.strokeStyle=tint
        c.moveTo(14,y);c.quadraticCurveTo(width/2,14-y,width-14,y);c.stroke()
    }
    Txt {y:18;anchors.horizontalCenter:parent.horizontalCenter;text:"银 幕";font.pixelSize:12}
}
