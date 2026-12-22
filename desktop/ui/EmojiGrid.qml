import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
ChatPopup {
    id:picker;objectName:"emojiPicker"
    signal selected(string mark)
    property bool reactions:false
    property int category:0
    readonly property var names:["最近","笑脸","手势","爱心","食物","其他"]
    readonly property var catalog:[
        ["😂","笑哭",1],["😭","哭",1],["😮","惊讶",1],["😱","害怕",1],["🤣","笑",1],["😍","喜欢",1],
        ["🥹","感动",1],["🤔","思考",1],["😅","汗",1],["😴","睡觉",1],["🤫","安静",1],["🤯","震惊",1],
        ["😡","生气",1],["🙈","不看",1],["👍","赞",2],["👎","踩",2],["👏","鼓掌",2],["🙏","感谢",2],
        ["❤️","红心爱心",3],["💔","心碎",3],["💐","花",3],["🍿","爆米花",4],["🍅","番茄西红柿",4],
        ["🥚","鸡蛋",4],["☕","咖啡",4],["🍻","啤酒",4],["🥤","饮料",4],["🎬","电影",5],["🎉","庆祝",5],
        ["💯","满分",5],["🔥","火",5],["👀","眼睛",5],["👻","鬼",5],["💀","骷髅",5],["🚀","火箭",5],["🎞️","胶片",5]]
    property var recent:["👍","❤️","😂","😮","👏","🍿"]
    function remember(mark){recent=[mark].concat(recent.filter(e=>e!==mark)).slice(0,24)}
    readonly property int cols:Math.max(1,Math.min(8,Math.floor(((view?.width||0)-40)/36)))
    desiredWidth:cols*36+18;desiredHeight:264
    onOpened:{query.clear();category=0}
    ColumnLayout {
        anchors.fill:parent;spacing:3
        TextField {
            id:query;placeholderText:"搜索表情";placeholderTextColor:Theme.dim;Layout.fillWidth:true;Layout.preferredHeight:30
            background:Rectangle {radius:7;color:Theme.field}
            color:Theme.ink;selectByMouse:true
        }
        GridView {
            id:items;clip:true;Layout.fillWidth:true;Layout.fillHeight:true;cellWidth:36;cellHeight:36
            model:!picker.visible?[]:query.text?picker.catalog.filter(a=>a[1].includes(query.text)||a[0].includes(query.text)).map(a=>a[0]):
                picker.category?picker.catalog.filter(a=>a[2]===picker.category).map(a=>a[0]):picker.recent.concat(picker.catalog.map(a=>a[0]).filter(m=>!picker.recent.includes(m)))
            delegate:Btn {
                required property string modelData
                width:36;height:36;text:modelData;pixels:21;focusPolicy:Qt.NoFocus
                onClicked:{const m=modelData;picker.remember(m);picker.selected(m);if(picker.reactions)picker.close()}
            }
        }
        Flickable {
            Layout.fillWidth:true;Layout.preferredHeight:30;contentWidth:tabs.width;clip:true
            Row {
                id:tabs
                Repeater {
                    model:picker.names
                    Btn {
                        required property string modelData;required property int index
                        text:modelData;width:Math.max(38,(picker.width-16)/6);height:28;pixels:12
                        checked:index===picker.category;onClicked:{picker.category=index;query.clear();items.positionViewAtBeginning()}
                    }
                }
            }
        }
    }
}
