import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
Column {
    id:style;property bool expanded:false
    property var before:null
    readonly property var cfg:desk.interaction
    readonly property var presets:[[22,70,3,0,3],[26,85,3,0,0],[30,100,4,1,0]]
    readonly property var fields:["size","opacity","speed","region","lanes"]
    function apply(values){
        for(let i=0;i<fields.length;i++)desk.configureInteraction(fields[i],values[i])
    }
    spacing:5
    Row {
        width:parent.width
        Repeater {
            model:["清爽","标准","热闹"]
            Btn {
                required property int index
                required property string modelData
                width:style.width/3;height:31;text:modelData
                checked:style.fields.every((k,j)=>style.cfg[k]===style.presets[index][j])
                onClicked:style.apply(style.presets[index])
            }
        }
    }
    component Adjust:RowLayout {
        required property var spec
        width:style.width;height:31
        Txt {text:spec[0];Layout.preferredWidth:58;font.pixelSize:13}
        Slider {
            id:slider;Layout.fillWidth:true;Layout.minimumWidth:28;from:spec[2];to:spec[3];stepSize:spec[4]
            value:style.cfg[spec[1]];snapMode:Slider.SnapAlways
            onMoved:desk.configureInteraction(spec[1],Math.round(value))
        }
        Txt {text:spec[5]?spec[5][Math.round(slider.value)]:Math.round(slider.value)+(spec[1]==="opacity"?"%":"");Layout.preferredWidth:40;font.pixelSize:13;color:Theme.dim}
    }
    Adjust {spec:["字号","size",16,40,1]}
    Adjust {spec:["不透明度","opacity",20,100,5]}
    Adjust {spec:["速度","speed",1,5,1,["","很慢","慢","标准","快","很快"]]}
    Adjust {spec:["显示区域","region",0,3,1,["¼","½","¾","全屏"]]}
    Item {
        width:parent.width;clip:true;height:style.expanded?extra.implicitHeight:0
        Behavior on height {NumberAnimation {duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
        Column {
            id:extra;width:parent.width
            Adjust {spec:["轨道数量","lanes",0,12,1,["自动",1,2,3,4,5,6,7,8,9,10,11,12]]}
            Adjust {spec:["描边","stroke",0,2,1,["无","细","粗"]]}
            Repeater {
                model:[["防重叠","avoid"],["避开字幕","subtitles"],["显示昵称","names"]]
                RowLayout {
                    required property var modelData;width:style.width;height:32
                    Txt {text:modelData[0];Layout.fillWidth:true}
                    SwitchBar {checked:!!style.cfg[modelData[1]];onClicked:desk.configureInteraction(modelData[1],checked)}
                }
            }
        }
    }
    RowLayout {
        width:parent.width;height:32
        Btn {text:style.expanded?"收起  ⌃":"更多  ⌄";onClicked:style.expanded=!style.expanded}
        Item {Layout.fillWidth:true}
        Btn {
            text:undo.running?"撤销":"恢复默认"
            onClicked:{
                if(undo.running){
                    undo.stop()
                    for(let k of style.fields.concat(["stroke","avoid","subtitles","names"]))desk.configureInteraction(k,style.before[k])
                }else{
                    style.before=Object.assign({},style.cfg);desk.configureInteraction("reset",true);undo.start()
                }
            }
        }
    }
    Timer {id:undo;interval:6000}
}
