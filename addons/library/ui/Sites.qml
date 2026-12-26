import QtQuick
import QtQuick.Controls.Basic as C
import "qrc:/ui" as B

// 搜索来源: switch them, add, change and remove own ones.
C.Popup {
    id:box;objectName:"siteSheet"
    property var provider:null
    readonly property var sites:provider?.searchSites||[]
    property bool form:false
    property string old
    property int kind:0
    property string error
    property bool translate:true
    parent:C.Overlay.overlay;anchors.centerIn:parent;modal:true;focus:true;padding:20;width:Math.min(480,(parent?.width||500)-24)
    onAboutToShow:{form=false;error="";translate=!provider||provider.setting("search/translate")}
    function edit(s){old=s?.name||"";name.text=old;address.text=s?.url||"";kind=s?.kind==="web"?1:0;error="";form=true;name.forceActiveFocus()}
    function save(){error=provider.storeSite(old,{name:name.text,url:address.text,kind:kind?"web":"rss"});if(!error)form=false}
    function host(url){return String(url||"").replace(/^https:\/\//,"").split("/")[0]}
    enter:Transition {NumberAnimation {property:"opacity";from:0;to:1;duration:B.Theme.motion}}
    exit:Transition {NumberAnimation {property:"opacity";to:0;duration:B.Theme.fast}}
    background:Rectangle {color:B.Theme.card;radius:18;border.color:B.Theme.edge}
    C.Overlay.modal:Rectangle {color:"#8c050911"}
    contentItem:Column {
        spacing:14
        Item {
            width:parent.width;height:32
            B.Txt {height:32;text:!box.form?"搜索来源":box.old?"编辑来源":"添加来源";font.pixelSize:18;font.bold:true}
            B.Btn {anchors.right:parent.right;width:32;height:32;symbol:"close";size:16;tip:"关闭";onClicked:box.close()}
        }
        Flickable {
            visible:!box.form;width:parent.width;height:Math.min(contentHeight,Math.max(120,(box.parent?.height||600)-220));contentHeight:list.height;clip:true;boundsBehavior:Flickable.StopAtBounds
            C.ScrollBar.vertical:B.Scroll {}
            Column {
                id:list;width:parent.width;spacing:4
                Repeater {
                    model:box.sites
                    Item {
                        id:line
                        required property var modelData
                        width:list.width;height:48
                        B.SwitchBar {id:flag;anchors.verticalCenter:parent.verticalCenter;checked:line.modelData.enabled!==false;Accessible.name:line.modelData.name;onClicked:box.provider.useSite(line.modelData.name,checked)}
                        Column {
                            x:56;anchors.verticalCenter:parent.verticalCenter;width:parent.width-x-(keys.visible?80:6)
                            B.Txt {width:parent.width;text:line.modelData.name;font.weight:Font.DemiBold;font.pixelSize:14}
                            B.Txt {width:parent.width;text:({web:"网页搜索",rss:"RSS 搜索"}[line.modelData.kind]||"内置搜索")+" · "+box.host(line.modelData.url);font.pixelSize:12;color:B.Theme.dim}
                        }
                        Row {
                            id:keys;visible:!line.modelData.builtin;anchors.right:parent.right;anchors.rightMargin:8;anchors.verticalCenter:parent.verticalCenter;spacing:2
                            B.Btn {width:32;height:32;symbol:"settings";size:15;tip:"编辑";onClicked:box.edit(line.modelData)}
                            B.Btn {width:32;height:32;symbol:"trash";size:15;tip:"移除";onClicked:box.provider.dropSite(line.modelData.name)}
                        }
                    }
                }
                Rectangle {width:parent.width-8;height:1;color:B.Theme.line}
                Item {
                    width:list.width;height:48
                    B.SwitchBar {anchors.verticalCenter:parent.verticalCenter;checked:box.translate;Accessible.name:"同时用译名搜索";onClicked:{box.translate=checked;box.provider.preference("search/translate",checked)}}
                    Column {x:56;anchors.verticalCenter:parent.verticalCenter;B.Txt {text:"同时用译名搜索";font.weight:Font.DemiBold;font.pixelSize:14}B.Txt {text:"Wikidata";font.pixelSize:12;color:B.Theme.dim}}
                }
            }
        }
        component Line:Item {
            property alias label:word.text
            default property alias body:place.data
            width:parent?.width||0;height:38
            B.Txt {id:word;height:38;color:B.Theme.dim}
            Item {id:place;x:86;width:parent.width-86;height:38}
        }
        Column {
            visible:box.form;width:parent.width;spacing:10
            Line {label:"名称";B.Field {id:name;objectName:"siteName";width:parent.width;height:38;maximumLength:28;onTextEdited:box.error="";onAccepted:box.save()}}
            Line {label:"方式";B.Segmented {width:210;y:2;height:34;model:["RSS 搜索","网页搜索"];currentIndex:box.kind;onPicked:i=>box.kind=i}}
            Line {label:"搜索地址";B.Field {id:address;objectName:"siteUrl";width:parent.width;height:38;maximumLength:1500;placeholderText:"https://example.org/search?q={q}";onTextEdited:box.error="";onAccepted:box.save()}}
            B.Txt {objectName:"siteError";visible:!!box.error;width:parent.width;wrapMode:Text.Wrap;text:box.error;color:B.Theme.red;font.pixelSize:13}
        }
        Item {
            width:parent.width;height:36
            B.Btn {objectName:"addSite";visible:!box.form;height:36;kind:"normal";symbol:"plus";size:16;text:"添加来源";onClicked:box.edit(null)}
            Row {
                anchors.right:parent.right;spacing:8
                B.Btn {visible:box.form;height:36;kind:"normal";text:"取消";onClicked:box.form=false}
                B.Btn {objectName:"siteSave";height:36;kind:"primary";text:!box.form?"完成":box.old?"保存":"添加";onClicked:if(box.form)box.save();else box.close()}
            }
        }
    }
}
