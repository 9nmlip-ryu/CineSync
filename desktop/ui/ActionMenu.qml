import QtQuick
import QtQuick.Controls.Basic

Menu {
    id:menu
    padding:5
    margins:8
    // Every colour of a row comes from the theme. What is left out would follow
    // Windows, and that may be light while the app is dark, or the other way round.
    palette.windowText:Theme.ink
    palette.mid:Theme.line
    palette.light:Theme.hover
    palette.midlight:Theme.selected
    palette.disabled.windowText:Theme.dim
    // Basic's default background supplies the menu width. The ListView alone
    // only measures height, so a custom background must size the rows too.
    FontMetrics {id:metrics;font:menu.font}
    implicitWidth:{
        let preferred=196
        for(let i=0;i<count;++i){
            const row=itemAt(i)
            if(row&&row.text)preferred=Math.max(preferred,Math.ceil(metrics.advanceWidth(row.text))+40)
        }
        return Math.min(preferred,Overlay.overlay?Overlay.overlay.width:preferred)
    }
    background:Rectangle {radius:9;color:Theme.card;border.color:Theme.edge}
    // Rows that do not apply are hidden, but Qt's arrow keys would still stop on them.
    function skipHidden(){
        for(let i=0;i<count;++i){
            const row=itemAt(i)
            if(row&&row.activeFocusOnTab)row.activeFocusOnTab=Qt.binding(()=>row.visible)
        }
    }
    onAboutToShow:{
        skipHidden()
        // While it grows, the content is scaled as one picture. The list is
        // created with the menu, so bind to it when the menu first opens.
        if(contentItem){contentItem.layer.smooth=true;contentItem.layer.enabled=Qt.binding(()=>menu.scale!==1)}
    }
    enter:Transition {
        NumberAnimation {property:"opacity";from:0;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
        NumberAnimation {property:"scale";from:.985;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
    }
    exit:Transition {NumberAnimation {property:"opacity";to:0;duration:Theme.fast;easing.type:Easing.InCubic}}
}
