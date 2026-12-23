import QtQuick

// Light on the poster. Drawn once, afterwards it only moves.
Item {
    id:shine
    required property var sway
    anchors.fill:parent;anchors.margins:2;clip:true;visible:sway.k>0
    Canvas {
        width:parent.width*1.9;height:parent.height*1.9
        x:-parent.width*.45+shine.sway.x_*width*.34;y:-parent.height*.45+shine.sway.y_*height*.34
        opacity:shine.sway.k
        onVisibleChanged:if(visible)requestPaint()
        onWidthChanged:requestPaint()
        onHeightChanged:requestPaint()
        onPaint:{
            const c=getContext("2d")
            c.reset();c.scale(width/200,height/200)
            const g=c.createRadialGradient(100,100,0,100,100,100)
            g.addColorStop(0,"#42ffffff");g.addColorStop(.55,"#14ffffff");g.addColorStop(1,"#00ffffff")
            c.fillStyle=g;c.fillRect(0,0,200,200)
        }
    }
}
