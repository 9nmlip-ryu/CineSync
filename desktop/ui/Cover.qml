import QtQuick

// The picture of a film. Without a poster it is cut from the wide picture with
// the title on it, and without any picture it is a cover made of the title.
Rectangle {
    id:cover
    property string poster
    property string still
    property string title
    property string source           // where it comes from, for films of the web
    property int fine:360            // width of the decoded picture
    readonly property bool small:width<70
    readonly property bool usesPoster:!!poster&&pic.status!==Image.Error
    readonly property bool usesStill:!usesPoster&&!!still&&frame.status!==Image.Error
    // Nothing but the ground while a picture is on its way.
    readonly property bool painted:!usesPoster&&!usesStill
    readonly property var tones:{
        const all=[["#285679","#112034","#eeb674"],["#265e62","#112931","#81dcc2"],["#665180","#251e38","#f9c7a8"],["#854846","#351e32","#ffae72"],
            ["#405c86","#1e2743","#a8d8ed"],["#75583e","#2b2227","#f8cf88"],["#325256","#0e2634","#ace7e4"],["#624056","#281c30","#f8a798"]]
        let n=0
        for(const c of title)n=(n*31+c.codePointAt(0))%9973
        return all[n%8]
    }
    color:painted||usesStill?tones[1]:Theme.mix(Theme.card,Theme.brand,.065);clip:true
    gradient:painted?sky:null
    Gradient {id:sky;GradientStop {position:0;color:cover.tones[0]}GradientStop {position:1;color:cover.tones[1]}}
    Image {
        id:pic;objectName:"homePrintedPoster";anchors.fill:parent
        source:cover.poster;visible:cover.usesPoster
        fillMode:Image.PreserveAspectCrop;asynchronous:true;sourceSize.width:cover.fine;mipmap:true
    }
    Image {
        id:frame;anchors.fill:parent
        source:cover.usesPoster?"":cover.still;visible:cover.usesStill
        fillMode:Image.PreserveAspectCrop;asynchronous:true;sourceSize.height:cover.small?144:420;mipmap:true
    }
    Rectangle {
        visible:cover.usesStill&&!cover.small&&frame.status===Image.Ready;anchors.fill:parent
        gradient:Gradient {GradientStop {position:.38;color:"#00070b11"}GradientStop {position:1;color:"#e6070b11"}}
    }
    Item {
        anchors.fill:parent;visible:cover.painted
        Rectangle {width:parent.width*.4;height:width;radius:width/2;x:parent.width*.5;y:parent.height*.42;color:cover.tones[2];opacity:.92}
        Repeater {
            model:3
            Rectangle {
                required property int index
                width:parent.width*1.6;height:parent.height;x:-parent.width*.28;y:parent.height*(.62+index*.1)
                rotation:(index===1?1:-1)*21;color:cover.tones[1];opacity:.58+index*.2;antialiasing:true
            }
        }
    }
    Txt {
        objectName:"coverTitle"
        visible:cover.painted||cover.usesStill&&frame.status===Image.Ready&&!cover.small
        // On a small one the first two letters.
        text:cover.small?Array.from(cover.title.replace(/^[【「《\s]+/,"")).slice(0,2).join(""):cover.title
        x:cover.small?0:parent.width*.09;width:parent.width-2*x;horizontalAlignment:cover.small?Text.AlignHCenter:Text.AlignLeft
        y:cover.small?parent.height*.12:cover.painted?parent.height*.07:parent.height*.94-height
        color:"white";font.bold:true;font.pixelSize:cover.small?Math.round(cover.width*.34):Math.max(12,Math.min(20,Math.round(cover.width*.135)))
        wrapMode:cover.small?Text.NoWrap:Text.Wrap;maximumLineCount:cover.small?1:3
    }
    Txt {
        visible:cover.painted&&!cover.small&&!!cover.source;x:parent.width*.09;y:parent.height*.94-height;width:parent.width-2*x
        text:cover.source;color:"#d8ffffff";font.pixelSize:Math.max(10,Math.min(12,Math.round(cover.width*.09)))
    }
}
