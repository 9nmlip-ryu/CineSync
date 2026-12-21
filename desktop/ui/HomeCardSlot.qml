import QtQuick

// Optional interface shared by panel and workspace providers. Keep the card's
// lifetime separate from its panel. Hiding a card never wakes or stops a module.
Item {
    id:slot
    required property var entry
    required property bool awake
    required property bool simple
    signal open()
    readonly property var provider:entry?.provider??null
    readonly property string url:entry?.url||""
    objectName:"homeCard-"+(entry?.key||"")
    property Item instance
    // Coalesce provider and URL changes. A timer owned by the slot cannot fire
    // after a remove, unlike a pending callback on a recycled delegate.
    Timer {id:loadCard;interval:0;onTriggered:slot.reload()}
    function reload(){
        if(instance){
            instance.visible=false
            instance.destroy()
            instance=null
        }
        if(!provider||!entry?.key?.startsWith("addon:"))return
        const prefix="qrc:/addons/"+entry.key.slice(6)+"/"
        if(!url.startsWith(prefix)||!url.endsWith(".qml"))return
        const parts=url.slice(prefix.length).split("/")
        if(parts.some(p=>!p||p==="."||p===".."||/[\\%?#]/.test(p)))return
        // Only instantiate a complete local component. In particular an invalid
        // resource must never be passed to Loader.setSource with initial props.
        const component=Qt.createComponent(url,Component.PreferSynchronous)
        if(component.status!==Component.Ready)return
        const card=component.createObject(slot,{
            provider:slot.provider,
            simple:Qt.binding(()=>slot.simple),
            awake:Qt.binding(()=>slot.awake)
        })
        if(!card)return
        if(!(card instanceof Item)||typeof card.open!=="function"||typeof card.open.connect!=="function"){
            card.destroy()
            return
        }
        card.anchors.fill=slot
        card.open.connect(slot.open)
        instance=card
    }
    Component.onCompleted:loadCard.restart()
    onUrlChanged:loadCard.restart()
    onProviderChanged:loadCard.restart()
    Column {
        visible:!slot.instance&&!loadCard.running
        anchors.centerIn:parent;width:Math.max(0,parent.width-40);spacing:12
        Txt {text:slot.entry?.label||"";font.pixelSize:19;font.bold:true;width:parent.width;elide:Text.ElideRight}
        Txt {color:Theme.dim;width:parent.width;wrapMode:Text.Wrap;font.pixelSize:13
            text:slot.url?"卡片暂时不可用，仍可打开模组":"当前版本未提供首页卡片"}
        Btn {objectName:"homeFallback-"+(slot.entry?.key||"");text:"打开模组";kind:"normal";onClicked:slot.open()}
    }
}
