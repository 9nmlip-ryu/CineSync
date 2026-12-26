import QtQuick
import QtQuick.Controls.Basic as C
import "qrc:/ui" as B

// 下载设置, with a second page for the connections and the disk.
C.Popup {
    id:box;objectName:"loadOptions"
    property var desk:null
    property var provider:null
    property bool deep:false
    property var now:({})
    property string error
    parent:C.Overlay.overlay;anchors.centerIn:parent;modal:true;focus:true;padding:20;width:Math.min(520,(parent?.width||520)-24)
    onAboutToShow:{deep=false;error="";now=desk?desk.settings():({})}
    function put(k,v){now=Object.assign({},now,{[k]:v})}
    function save(){error=desk.save(now);if(!error)close()}
    enter:Transition {NumberAnimation {property:"opacity";from:0;to:1;duration:B.Theme.motion}}
    exit:Transition {NumberAnimation {property:"opacity";to:0;duration:B.Theme.fast}}
    background:Rectangle {color:B.Theme.card;radius:18;border.color:B.Theme.edge}
    C.Overlay.modal:Rectangle {color:"#8c050911"}
    component Line:Item {
        property alias label:word.text
        default property alias body:place.data
        width:parent?.width||0;height:visible?42:0
        B.Txt {id:word;height:parent.height;font.pixelSize:14}
        Row {id:place;anchors.right:parent.right;height:parent.height;spacing:8}
    }
    component Num:B.Field {
        property string key
        property int least:0
        property int most:1000000
        width:92;height:34;anchors.verticalCenter:parent.verticalCenter;horizontalAlignment:Text.AlignRight;validator:IntValidator {bottom:0;top:9999999}
        text:box.now[key]?box.now[key]:"";placeholderText:least?"":"不限";Accessible.name:key
        onEditingFinished:{box.put(key,Math.max(least,Math.min(most,Number(text)||least)));text=Qt.binding(()=>box.now[key]?box.now[key]:"")}
    }
    component Unit:B.Txt {height:parent.height;width:40;font.pixelSize:12;color:B.Theme.dim}
    component Flag:B.SwitchBar {property string key;anchors.verticalCenter:parent.verticalCenter;checked:!!box.now[key];Accessible.name:parent.parent.label;onClicked:box.put(key,checked)}
    component Pick:B.Segmented {property string key;property var values:[0,1,2];anchors.verticalCenter:parent.verticalCenter;height:34;currentIndex:Math.max(0,values.indexOf(box.now[key]));onPicked:i=>box.put(key,values[i])}
    component Step:Row {
        property string key
        property int least:0
        property int most:10
        height:parent.height;spacing:2
        B.Btn {width:30;height:30;anchors.verticalCenter:parent.verticalCenter;symbol:"left";size:14;tip:"减少";enabled:box.now[parent.key]>parent.least;onClicked:box.put(parent.key,box.now[parent.key]-1)}
        B.Txt {width:30;height:parent.height;horizontalAlignment:Text.AlignHCenter;font.bold:true;text:box.now[parent.key]??""}
        B.Btn {width:30;height:30;anchors.verticalCenter:parent.verticalCenter;symbol:"right";size:14;tip:"增加";enabled:box.now[parent.key]<parent.most;onClicked:box.put(parent.key,box.now[parent.key]+1)}
    }
    contentItem:Column {
        spacing:10
        Item {
            width:parent.width;height:32
            B.Txt {height:32;text:box.deep?"连接和磁盘":"下载设置";font.pixelSize:18;font.bold:true}
            B.Btn {anchors.right:parent.right;width:32;height:32;symbol:"close";size:16;tip:"关闭";onClicked:box.close()}
        }
        Flickable {
            width:parent.width;height:Math.min(contentHeight,Math.max(140,(box.parent?.height||600)-170));contentHeight:box.deep?second.height:first.height;clip:true;boundsBehavior:Flickable.StopAtBounds
            C.ScrollBar.vertical:B.Scroll {}
            Column {
                id:first;visible:!box.deep;width:parent.width-8
                Line {label:"保存位置"
                    B.Txt {height:parent.height;width:Math.min(implicitWidth,220);elide:Text.ElideMiddle;font.pixelSize:13;color:B.Theme.dim;text:box.now.root||"还没有选择"}
                    B.Btn {objectName:"loadFolder";anchors.verticalCenter:parent.verticalCenter;height:32;pixels:13;kind:"normal";text:"更改";onClicked:box.desk.pickFolder(box.now.root||"")}}
                Line {label:"同时下载";Step {key:"active";least:1;most:box.now.maxActive||10}}
                Line {label:"下载限速";Num {key:"down"}Unit {text:"KB/s"}}
                Line {label:"上传限速";Num {key:"up"}Unit {text:"KB/s"}}
                Line {label:"通话或观影时";Pick {objectName:"loadPolicy";key:"policy";width:252;model:["照常下载","限速","暂停"]}}
                Line {visible:box.now.policy===1;label:"那时的下载";Num {key:"quietDown";least:1}Unit {text:"KB/s"}}
                Line {visible:box.now.policy===1;label:"那时的上传";Num {key:"quietUp";least:1}Unit {text:"KB/s"}}
                Line {label:"离开影视库后继续下载";Flag {key:"background"}}
                Line {label:"下载完成后做种";Flag {key:"seed"}}
                Line {label:"自动清除记录";Pick {objectName:"loadKeep";key:"keep";values:[0,7,30,90];width:270;model:["不删除","7 天","30 天","90 天"]}}
            }
            Column {
                id:second;visible:box.deep;width:parent.width-8
                Line {label:"最多连接";Num {key:"peers";least:8;most:512}Unit {text:"个"}}
                Line {label:"磁盘线程";Pick {key:"disk";values:[1,2,4];width:150;model:["1","2","4"]}}
                Line {label:"内存缓存";Num {key:"cache";least:8;most:128}Unit {text:"MB"}}
                Line {label:"寻找来源最多等";Num {key:"wait";most:1440}Unit {text:"分钟"}}
                Line {label:"UPnP 端口映射";Flag {key:"upnp"}}
                Line {label:"NAT-PMP 端口映射";Flag {key:"natpmp"}}
                Line {label:"下载哪些文件";Pick {key:"files";width:270;model:["每次选择","全部","排除附加"]}}
                Line {label:"已有时保留两个版本";Flag {key:"versions"}}
                Line {label:"其他"
                    B.Btn {anchors.verticalCenter:parent.verticalCenter;height:32;pixels:13;kind:"normal";text:"清理下载缓存…";onClicked:{box.close();Qt.callLater(()=>box.provider.action("bt-cache",0))}}}
            }
        }
        B.Txt {visible:!!box.error;width:parent.width;text:box.error;color:B.Theme.red;font.pixelSize:13}
        Item {
            width:parent.width;height:36
            B.Btn {objectName:"loadDeep";height:36;kind:"normal";text:box.deep?"返回":"连接和磁盘";onClicked:box.deep=!box.deep}
            Row {anchors.right:parent.right;spacing:8
                B.Btn {height:36;kind:"normal";text:"取消";onClicked:box.close()}
                B.Btn {objectName:"loadSave";height:36;kind:"primary";text:"保存";onClicked:{forceActiveFocus();box.save()}}}
        }
    }
    Connections {target:box.desk;function onFolderPicked(path){if(box.visible)box.put("root",path)}}
}
