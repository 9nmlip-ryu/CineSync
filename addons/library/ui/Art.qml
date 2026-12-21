import QtQuick
import "qrc:/ui" as B

Rectangle {
    id: art
    required property var work
    property bool wide: false
    property var tones: [["#285679","#112034","#eeb674"],["#265e62","#112931","#81dcc2"],
        ["#665180","#251e38","#f9c7a8"],["#854846","#351e32","#ffae72"],
        ["#405c86","#1e2743","#a8d8ed"],["#75583e","#2b2227","#f8cf88"],
        ["#325256","#0e2634","#ace7e4"],["#624056","#281c30","#f8a798"]][work?work.hue:0]
    color:tones[1]
    clip:true
    gradient: Gradient {
        GradientStop {position:0;color:art.tones[0]}
        GradientStop {position:1;color:art.tones[1]}
    }
    Item {
        visible:photo.status!==Image.Ready
        anchors.fill:parent
        Canvas {
            id:sky
            visible:art.wide
            anchors.fill:parent
            property var palette:art.tones
            onPaletteChanged:requestPaint()
            onWidthChanged:requestPaint()
            onHeightChanged:requestPaint()
            onVisibleChanged:if(visible)requestPaint()
            onPaint:{
                if(!visible||width<=0||height<=0)return
                let c=getContext("2d"),w=width,h=height
                c.clearRect(0,0,w,h)
                let seed=105+(art.work?art.work.hue:0)
                function rnd(){seed=(seed*16807)%2147483647;return seed/2147483647}
                function disc(x,y,r,fill){
                    c.fillStyle=fill;c.beginPath();c.arc(x,y,r,0,Math.PI*2);c.fill()
                }
                let bg=c.createLinearGradient(0,0,w,h)
                bg.addColorStop(0,palette[1]);bg.addColorStop(.61,palette[0]);bg.addColorStop(1,"#ba7378")
                c.fillStyle=bg;c.fillRect(0,0,w,h)
                for(let i=0;i<155;i++)disc(rnd()*w,rnd()*h,.35+rnd()*.85,"#daeaff")
                let x=w*.87,y=h*.99,r=h*.88
                let planet=c.createRadialGradient(x,y,1,x,y,r)
                planet.addColorStop(0,"#090f1f");planet.addColorStop(.79,"#101d38")
                planet.addColorStop(.965,palette[0]);planet.addColorStop(.995,"#bdd0e7");planet.addColorStop(1,"#ffdfbe")
                disc(x,y,r,planet)
                c.save()
                c.translate(x-.22*r,y-.46*r);c.rotate(-.39);c.scale(1,.17)
                for(let i=0;i<6;i++){
                    c.beginPath();c.arc(0,0,r*(1.2+i*.067),0,Math.PI)
                    c.lineWidth=i===2?16:3;c.strokeStyle=i%2===0?"#dab49f":"#abb9d2";c.stroke()
                }
                c.restore()
                let sx=x-r*.82,sy=y-r*.57
                let glow=c.createRadialGradient(sx,sy,1,sx,sy,r*.58)
                glow.addColorStop(0,"#fffde0");glow.addColorStop(.1,"#ffd799");glow.addColorStop(.5,"rgba(255,138,100,.42)");glow.addColorStop(1,"rgba(255,138,100,0)")
                disc(sx,sy,r*.58,glow);disc(sx,sy,3,"#fffcdb")
                c.strokeStyle="#ffd9b6";c.lineWidth=.7;c.beginPath();c.moveTo(sx-r*.6,sy);c.lineTo(sx+.94*r,sy);c.stroke()
                disc(w*.71,h*.21,4,"#182038");disc(w*.94,h*.31,9,"#121a32")
            }
        }
        Rectangle {
            visible:!art.wide
            width:art.wide?parent.height*.72:parent.width*.47
            height:width;radius:width/2
            x:parent.width*(art.wide?.75:.42)-width*.28
            y:parent.height*.16
            color:art.tones[2]
        }
        Repeater {
            model:art.wide?0:3
            Rectangle {
                required property int index
                width:parent.width*1.6;height:parent.height
                x:-parent.width*.28;y:parent.height*(.5+index*.11)
                rotation:(index===1?1:-1)*(art.wide?8:21)
                color:art.tones[1];opacity:.58+index*.2
            }
        }
        Image {
            id:still
            visible:!art.wide
            source:visible&&art.work?art.work.still||art.work.banner||"":""
            anchors.fill:parent;asynchronous:true
            fillMode:Image.PreserveAspectCrop
            horizontalAlignment:Image.AlignHCenter;verticalAlignment:Image.AlignVCenter
            sourceSize.height:art.width>85?420:144
            mipmap:true
        }
        Rectangle {
            visible:!art.wide && art.width>85 && still.status===Image.Ready
            anchors.fill:parent
            gradient:Gradient {
                GradientStop {position:.38;color:"#00070b11"}
                GradientStop {position:1;color:"#e6070b11"}
            }
        }
        Text {
            readonly property bool small:art.width<=85
            visible:!art.wide && (!small||still.status!==Image.Ready)
            readonly property string title:art.work?art.work.title||"":""
            text:small?title.replace(/^[【「《\s]+/,"").slice(0,2):title
            textFormat:Text.PlainText
            anchors.horizontalCenter:parent.horizontalCenter
            anchors.bottom:parent.bottom;anchors.bottomMargin:small?parent.height*.12:parent.height*.08
            width:parent.width*(small?.90:.85)
            horizontalAlignment:small?Text.AlignHCenter:Text.AlignLeft
            color:"#fff";font.bold:true;font.pixelSize:small?Math.round(art.width*.35):Math.min(24,art.width*.14)
            wrapMode:Text.Wrap;maximumLineCount:3;elide:Text.ElideRight
        }
    }
    Image {
        id:photo;anchors.fill:parent
        opacity:!art.wide||status===Image.Ready?1:0
        Behavior on opacity {enabled:art.wide&&photo.status===Image.Ready;NumberAnimation {duration:B.Theme.motion}}
        source:art.work?(art.wide?art.work.banner:art.work.cover):""
        asynchronous:true;fillMode:Image.PreserveAspectCrop
        sourceSize.width:art.wide?1600:420
        verticalAlignment:Image.AlignVCenter
        mipmap:!art.wide
    }
    Image {
        visible:art.wide&&photo.status!==Image.Ready
        source:visible&&art.work?art.work.cover:""
        anchors.right:parent.right;anchors.rightMargin:parent.width*.045
        anchors.verticalCenter:parent.verticalCenter
        height:parent.height*.94;width:height*.76;sourceSize.height:460
        asynchronous:true;fillMode:Image.PreserveAspectFit
    }
    Rectangle {
        visible:art.wide;anchors.fill:parent
        gradient:Gradient {
            orientation:Gradient.Horizontal
            GradientStop {position:0;color:"#f5091422"}
            GradientStop {position:1;color:"#18091422"}
        }
    }
}
