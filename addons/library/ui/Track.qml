import QtQuick
import QtQuick.Controls.Basic as C
import "qrc:/ui" as B

// 追番设置: what most people need to follow a series. Everything else about versions is
// in Tracking.qml, one key away, and is kept as it is when it was not touched here.
C.Popup {
    id:box;objectName:"trackBox"
    property var service:null        // Tracker
    property var diary:null
    property var provider:null
    property var work:null
    property int season:1
    property int ident:0
    readonly property string key:work?work.id+"#"+season:""
    readonly property var rule:service?.state.current||({})
    readonly property bool known:!!rule.saved
    readonly property bool busy:!!service?.state.busy
    signal more(int ident)
    property int from:1
    property bool loads:false
    property int quality:1
    property int sub:0
    property int wait:0
    property bool touched:false      // the version part was changed here
    property var plan:null
    property string error
    readonly property var qualities:["4K","1080p","720p"]
    readonly property var subs:["简中","繁中",""]
    readonly property int last:plan?.eps.length?plan.eps[plan.eps.length-1].n:9999
    readonly property string when:{
        const eps=plan?.eps||[]
        if(!eps.length)return plan?.failed?"暂时取不到":"等待资料"
        const next=eps.find(e=>!e.out)
        if(!next)return "已经完结，共 "+last+" 集"
        const p=next.date.split("-").map(Number)
        return "每周"+"日一二三四五六"[new Date(p[0],p[1]-1,p[2]).getDay()]+(next.time?" "+next.time:"")+"，共 "+last+" 集"
    }
    function present(w,s,id){
        if(!service||!service.open(id))return
        work=w;season=s;ident=id;error="";touched=false
        plan=(diary?.followed()||[]).find(f=>f.key===key)||null
        const r=rule
        loads=!!r.enabled
        from=diary&&diary.startOf(key)>1?diary.startOf(key):Math.max(1,Math.min(last,plan?.next?.n||r.from||1))
        first=from
        const q=qualities.indexOf(r.target_quality||r.quality||r.prefer_quality||"1080p"),t=subs.indexOf(r.target_sub||r.sub||(known?"":r.prefer_sub||"简中"))
        quality=q<0?1:q;sub=t<0?2:t;wait=r.only?1:r.strategy===2&&Number(r.hours)===0?2:0
        open()
    }
    property int first:1
    function save(){
        if(loads){
            const r=rule,o={strategy:r.strategy??2,hours:r.hours??24,only:!!r.only,weekly:!!r.weekly,trash:!!r.trash,asDefault:false,
                locks:(r.locks||[]).join(","),teamAliases:(r.teamAliases||[]).join(","),target_team:r.target_team||"",target_quality:r.target_quality||"",
                target_sub:r.target_sub||"",target_codec:r.target_codec||"",term:r.term||"",team:r.team||"",quality:r.quality||"",sub:r.sub||"",codec:r.codec||"",
                from:known&&from===first?r.from:from,until:Number(r.until)||0,startTracking:true}
            if(touched||!known)Object.assign(o,{strategy:2,hours:wait===2?0:24,only:wait===1,quality:"",sub:"",target_quality:qualities[quality],target_sub:subs[sub]})
            service.save(o)
            if(!service.state.current?.enabled){error=service.state.message||"没有保存，请再试一次";return}
        }else if(rule.enabled)service.enable(rule.id,false)
        if(from!==first||from>1&&!known)diary?.startAt(key,from)
        if(work)provider.setWatchState(work.id,"following")
        close()
    }
    parent:C.Overlay.overlay;anchors.centerIn:parent;modal:true;focus:true;padding:20
    width:Math.min(460,(parent?.width||480)-24)
    onClosed:service?.close()
    enter:Transition {NumberAnimation {property:"opacity";from:0;to:1;duration:B.Theme.motion}NumberAnimation {property:"scale";from:B.Theme.still?1:.96;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}}
    exit:Transition {NumberAnimation {property:"opacity";to:0;duration:B.Theme.fast}}
    background:Rectangle {color:B.Theme.card;radius:18;border.color:B.Theme.edge}
    C.Overlay.modal:Rectangle {color:"#8c050911"}
    component Line:Item {
        property alias label:name.text
        default property alias body:place.data
        width:parent?.width||0;height:36
        B.Txt {id:name;height:parent.height;color:B.Theme.dim;font.pixelSize:14}
        Item {id:place;x:130;width:parent.width-130;height:parent.height}
    }
    contentItem:Column {
        spacing:12
        Item {
            width:parent.width;height:56
            Picture {id:face;width:37;height:56;radius:6;art:box.work&&box.provider?.shelf?box.provider.shelf.artOf(box.work):null}
            B.Txt {x:50;y:5;text:"追番设置";font.pixelSize:18;font.bold:true}
            B.Txt {x:50;y:31;width:parent.width-90;text:(box.work?.title||"")+(box.season>1?"  第 "+box.season+" 季":"");color:B.Theme.dim}
            B.Btn {anchors.right:parent.right;width:32;height:32;symbol:"close";size:16;tip:"关闭";onClicked:box.close()}
        }
        Line {label:"更新时间";B.Txt {height:36;width:parent.width;text:box.when;font.pixelSize:14}}
        Line {
            label:"从哪一集开始"
            Row {
                height:36;spacing:4
                B.Btn {objectName:"trackLess";anchors.verticalCenter:parent.verticalCenter;width:30;height:30;symbol:"left";size:15;enabled:box.from>1;tip:"往前一集";onClicked:--box.from}
                B.Txt {height:36;width:84;horizontalAlignment:Text.AlignHCenter;text:"第 "+box.from+" 集";font.pixelSize:14;font.bold:true}
                B.Btn {objectName:"trackMore";anchors.verticalCenter:parent.verticalCenter;width:30;height:30;symbol:"right";size:15;enabled:box.from<box.last;tip:"往后一集";onClicked:++box.from}
            }
        }
        Line {label:"有更新时";B.Segmented {objectName:"trackHow";width:Math.min(230,parent.width);height:34;y:1;model:["只提醒","自动下载"];currentIndex:box.loads?1:0;onPicked:i=>box.loads=i===1}}
        Line {visible:box.loads;label:"清晰度";B.Segmented {width:Math.min(230,parent.width);height:34;y:1;model:["2160p","1080p","720p"];currentIndex:box.quality;onPicked:i=>{box.quality=i;box.touched=true}}}
        Line {visible:box.loads;label:"字幕";B.Segmented {width:Math.min(230,parent.width);height:34;y:1;model:["简体","繁体","不限"];currentIndex:box.sub;onPicked:i=>{box.sub=i;box.touched=true}}}
        Line {visible:box.loads;label:"没有合适的版本";B.Segmented {width:Math.min(260,parent.width);height:34;y:1;model:["等一天","一直等","换别的"];currentIndex:box.wait;onPicked:i=>{box.wait=i;box.touched=true}}}
        B.Txt {visible:!!box.error;width:parent.width;wrapMode:Text.Wrap;text:box.error;color:B.Theme.red;font.pixelSize:13}
        Item {
            width:parent.width;height:38
            Row {
                spacing:6;anchors.verticalCenter:parent.verticalCenter
                B.Btn {objectName:"trackStop";visible:!!box.plan;height:34;kind:"normal";text:"不再追";onClicked:{const k=box.key;box.close();box.diary.hide(k)}}
                B.Btn {objectName:"trackOptions";visible:box.loads;height:34;text:"更多选项";onClicked:{const id=box.ident;box.close();box.more(id)}}
            }
            Row {
                spacing:8;anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter
                B.Btn {height:34;kind:"normal";text:"取消";onClicked:box.close()}
                B.Btn {objectName:"trackSave";height:34;kind:"primary";enabled:!box.busy;text:box.plan?"保存":"开始追";onClicked:box.save()}
            }
        }
    }
}
