import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "qrc:/ui"

Popup {
    id: panel
    objectName: "trackingPanel"
    required property var service
    signal browseLocal()
    readonly property bool validEdit:startAt.acceptableInput&&!!term.text.trim()&&(!endAt.text||(endAt.acceptableInput&&Number(endAt.text)>=Number(startAt.text)))
    function saveRule(run){
        picks=[]
        const opts=options()
        opts.startTracking=run
        service.save(opts)
    }
    readonly property var s: service ? service.state : ({})
    readonly property var rule: s.current || ({})
    readonly property var rows: s.rows || []
    readonly property bool editing: !!rule.id
    property var picks: []
    property string lookupKey: ""
    readonly property bool stale: lookupKey !== JSON.stringify(options())
    function options() {
        return {strategy:policy.currentIndex,hours:Number(waitHours.text),only:only.checked,weekly:weekly.checked,
                trash:trash.checked,asDefault:defaults.checked,locks:locked.text,teamAliases:aliases.text,
                target_team:preferred.text,target_quality:qualityPref.currentIndex?qualityPref.currentText:"",
                target_sub:subPref.currentIndex?subPref.currentText:"",target_codec:codecPref.currentIndex?codecPref.currentText:"",
                term:term.text, team:team.text, quality:quality.currentIndex>0?quality.currentText:"",
                sub:sub.currentIndex>0?sub.currentText:"", codec:codec.currentIndex>0?codec.currentText:"",
                from:Number(startAt.text), until:Number(endAt.text)}
    }
    function restore() {
        picks = []; lookupKey = ""
        policy.currentIndex=rule.strategy||0;waitHours.text=String(rule.hours??12)
        only.checked=!!rule.only;weekly.checked=!!rule.weekly;trash.checked=!!rule.trash;defaults.checked=false
        preferred.text=rule.target_team||"";aliases.text=(rule.teamAliases||[]).join(",");locked.text=(rule.locks||[]).join(",")
        for(let pair of [[qualityPref,rule.target_quality],[subPref,rule.target_sub],[codecPref,rule.target_codec]])
            pair[0].currentIndex=Math.max(0,pair[0].model.indexOf(pair[1]))
        term.text = rule.term || ""; team.text = rule.team || ""
        for (let pair of [[quality,rule.quality],[sub,rule.sub],[codec,rule.codec]])
            pair[0].currentIndex = Math.max(0,pair[0].model.indexOf(pair[1]))
        startAt.text = String(rule.from||1); endAt.text = rule.until?String(rule.until):""
    }
    function present(fileId) {
        if (service && service.open(fileId)) { restore(); open() }
    }
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(846,parent?parent.width-36:800)
    height: Math.min(630,parent?parent.height-36:570)
    padding: 20; modal:true; focus:true
    closePolicy: Popup.CloseOnEscape
    onClosed: if (service) service.close()
    enter: Transition {NumberAnimation {property:"opacity"; from:0; to:1; duration:Theme.motion; easing.type:Easing.OutCubic}}
    exit: Transition {NumberAnimation {property:"opacity"; to:0; duration:Theme.fast}}
    background: Rectangle {color:Theme.card; radius:15; border.color:Theme.stroke}
    Overlay.modal: Rectangle {color:"#8c050911"}
    component Line: Txt {
        Layout.fillWidth:true; Layout.minimumWidth:0
        elide:Text.ElideRight
        HoverHandler {id:hover}
        ToolTip.visible: truncated && hover.hovered
        ToolTip.text: text; ToolTip.delay:400
    }
    component Hint: Line {color:Theme.dim; font.pixelSize:13}
    // The undo banner attaches to contentItem. Keep it outside the form layout.
    contentItem: Item {
        ColumnLayout {
            anchors.fill:parent
            spacing:10
            RowLayout {
                Btn {visible:panel.editing; text:"全部规则";enabled:!panel.s.busy;onClicked:panel.present(0)}
                Line {font.pixelSize:19;font.bold:true;text:panel.editing?(panel.rule.title+"   ·   第 "+panel.rule.season+" 季"):"管理追番"}
                Btn {visible:!panel.editing;text:"批量检查";enabled:!panel.s.busy;onClicked:panel.service.batchCheck()}
                Btn {text:"关闭";onClicked:panel.close()}
            }
            Hint {
                visible:panel.editing
                text:"本地 "+(panel.rule.count||0)+" 集   ·   已有至第 "+(panel.rule.last||0)+" 集   ·   "+
                     (panel.rule.gaps?"缺第 "+panel.rule.gaps+" 集":"此前无缺集")
            }
            RowLayout {
                visible:panel.editing;enabled:!panel.s.busy
                Field {id:term;Layout.fillWidth:true;placeholderText:"搜索片名";maximumLength:80}
                Txt {text:"从第"}
                Field {id:startAt;Layout.preferredWidth:60;validator:IntValidator{bottom:1;top:9999} maximumLength:4}
                Txt {text:"集追至"}
                Field {id:endAt;Layout.preferredWidth:72;placeholderText:"不限";validator:IntValidator{bottom:1;top:9999} maximumLength:4}
                Btn {objectName:"findEpisodes";text:"查找缺集";kind:"primary";enabled:!!term.text.trim()
                    onClicked:{panel.picks=[];panel.lookupKey=JSON.stringify(panel.options());panel.service.lookup(panel.options())}}
            }
            RowLayout {
                visible:panel.editing;enabled:!panel.s.busy
                Txt {text:"必须满足"}
                Field {id:team;Layout.fillWidth:true;placeholderText:panel.rule.prefer_team?"优先 "+panel.rule.prefer_team:"指定发布组（可选）";maximumLength:55}
                Combo {id:quality;Layout.preferredWidth:122;model:["全部画质","4K","1080p","720p","480p"]}
                Combo {id:sub;Layout.preferredWidth:124;model:["全部字幕","简中","繁中","简繁中","中日双语","中英双语","中文","无字幕"]}
                Combo {id:codec;Layout.preferredWidth:117;model:["全部编码","HEVC","AVC","AV1"]}
            }
            RowLayout {
                visible:panel.editing;enabled:!panel.s.busy
                Txt {text:"版本策略"}
                Combo {id:policy;objectName:"versionPolicy";Layout.preferredWidth:170;model:["保持现有","抢先看，后换版","优先等首选"]}
                Field {id:waitHours;visible:policy.currentIndex===2&&!only.checked;Layout.preferredWidth:54;text:"12";validator:IntValidator{bottom:0;top:720}}
                Txt {visible:waitHours.visible;text:"小时"}
                CheckBox {id:only;visible:policy.currentIndex===2;text:"只等首选";palette.windowText:Theme.ink}
                Btn {visible:policy.currentIndex>0;text:"检查已有版本";onClicked:{
                    const opts=panel.options();panel.lookupKey=JSON.stringify(opts);opts.checkExisting=true
                    panel.picks=[];panel.service.lookup(opts)
                }}
            }
            ColumnLayout {
                visible:panel.editing&&policy.currentIndex>0;enabled:!panel.s.busy;Layout.fillWidth:true
                RowLayout {
                    Txt {text:"优先选择"}
                    Field {id:preferred;Layout.fillWidth:true;placeholderText:panel.rule.stable_team||panel.rule.global_team||"首选组"}
                    Combo {id:qualityPref;Layout.preferredWidth:122;model:quality.model}
                    Combo {id:subPref;Layout.preferredWidth:124;model:sub.model}
                    Combo {id:codecPref;Layout.preferredWidth:117;model:codec.model}
                }
                RowLayout {
                    Field {id:aliases;Layout.fillWidth:true;placeholderText:"同组别名，逗号分隔"}
                    Field {id:locked;Layout.fillWidth:true;placeholderText:"锁定集号，如 1,3"}
                    CheckBox {id:defaults;text:"另存为全局偏好";palette.windowText:Theme.ink}
                }
                RowLayout {
                    CheckBox {id:weekly;text:"每周空闲检查本季";palette.windowText:Theme.ink}
                    CheckBox {id:trash;text:"7 天后将唯一配对的抢先版送回收站";palette.windowText:Theme.ink}
                    Btn {
                        readonly property var changes:panel.rule.undoable||[]
                        visible:changes.length>0;text:"撤销第 "+(changes[0]||"")+" 集换版"
                        onClicked:panel.service.undoVersion(panel.rule.id,Number(changes[0]))
                    }
                }
                Btn {
                    readonly property var pendingCopies:panel.rule.resumeOffers||[]
                    visible:pendingCopies.length>0
                    text:"核对第 "+(pendingCopies[0]||"")+" 集换版断点…"
                    onClicked:panel.service.confirmResume(panel.rule.id,Number(pendingCopies[0]))
                }
            }
            Hint {
                visible:panel.editing
                text:"查缺从第 1 集开始。开启后，每小时检索已启用的内置来源，仅自动下载指定范围内符合条件的单集。"
                wrapMode:Text.Wrap;elide:Text.ElideNone
            }
            RowLayout {
                visible:panel.editing;enabled:!panel.s.busy
                Btn {objectName:"saveTracking";text:"保存条件";kind:"normal";ink:Theme.accent;enabled:panel.validEdit
                    onClicked:panel.saveRule(false)}
                Btn {visible:!panel.rule.enabled;text:panel.rule.saved?"保存并恢复":"保存并开启自动下载";enabled:panel.validEdit
                    onClicked:panel.saveRule(true)}
                Btn {visible:!!panel.rule.enabled;text:"暂停下载";onClicked:panel.service.enable(panel.rule.id,false)}
                Item {Layout.fillWidth:true}
                Btn {text:panel.rows.length>24?"选前 24 集":"全选";visible:panel.rows.length>0&&!panel.stale;onClicked:panel.picks=panel.rows.slice(0,24).map((_,i)=>i)}
                Btn {text:(policy.currentIndex===2?"现在就下 (":"下载所选 (")+panel.picks.length+")";kind:"primary";enabled:panel.picks.length>0&&!panel.stale
                    onClicked:{panel.service.queue(panel.picks);panel.picks=[]}}
            }
            Rectangle {Layout.fillWidth:true;implicitHeight:1;color:Theme.stroke}
            RowLayout {
              spacing:8;visible:!!message.text
              Searching {objectName:"trackingWaiting";running:!!panel.s.busy;side:20}
              Hint {id:message;text:panel.rows.length&&panel.stale?"条件已修改，请重新查找缺集":
                panel.rows.length>24?"已选 "+panel.picks.length+" / "+panel.rows.length+" 集，每次最多下载 24 集":panel.s.message||""}
            }
            ListView {
                id: list;objectName:"trackingList"
                Layout.fillHeight:true;Layout.fillWidth:true;clip:true;spacing:6
                model:panel.editing?(panel.stale?[]:panel.rows):(panel.s.rules||[])
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    width:list.width-12;height:panel.editing?86:68;radius:8
                    color:Theme.card;border.color:Theme.stroke
                    RowLayout {
                        anchors.fill:parent;anchors.margins:10;spacing:10
                        CheckBox {
                            id:selector;visible:panel.editing;checked:panel.picks.indexOf(index)>=0
                            implicitWidth:28;implicitHeight:32
                            indicator: Rectangle {
                                anchors.centerIn:parent;implicitWidth:19;implicitHeight:19;radius:5
                                color:selector.checked?Theme.brand:Theme.btn
                                border.color:selector.checked||selector.hovered?Theme.accent:Theme.dim
                                Txt {anchors.centerIn:parent;text:"✓";font.bold:true;font.pixelSize:14;color:Theme.onBrand;visible:selector.checked}
                            }
                            enabled:!panel.s.busy&&(checked||panel.picks.length<24)
                            onClicked:panel.picks=checked?panel.picks.concat([index]):panel.picks.filter(i=>i!==index)
                        }
                        ColumnLayout {
                            spacing:2;Layout.fillWidth:true;Layout.minimumWidth:0
                            Line {font.bold:true;text:panel.editing?modelData.code+"   "+(modelData.replace?"换版":modelData.episode<=panel.rule.last?"缺集":"新集")+"   ·   "+modelData.summary:modelData.title+"   ·   第 "+modelData.season+" 季   ·   "+(modelData.enabled?"自动下载":"已暂停")}
                            Hint {text:panel.editing?modelData.why:modelData.status||""}
                            Hint {visible:panel.editing;text:(modelData.replace?"下载 "+(modelData.size||"待确认")+" · 峰值预留双份 · ":"")+(modelData.title||"")}
                        }
                        Btn {visible:panel.editing&&!!panel.rule.saved&&policy.currentIndex>0;text:"忽略"
                            onClicked:{panel.picks=[];panel.service.ignore(index)}
                        }
                        Btn {visible:!panel.editing;text:"查看";onClicked:if(panel.service.select(modelData.id))panel.restore()}
                        Btn {visible:!panel.editing;text:modelData.enabled?"暂停":"恢复";onClicked:panel.service.enable(modelData.id,!modelData.enabled)}
                        Btn {visible:!panel.editing;text:"删除规则";onClicked:panel.service.remove(modelData.id)}
                    }
                }
                ScrollBar.vertical: ScrollBar {}
                Column {
                    anchors.centerIn:parent;visible:list.count===0&&!panel.s.busy;spacing:12
                    Txt {color:Theme.dim;text:panel.editing?"查找缺集后可逐集选择推荐版本":"在本地剧集的季列表旁点击「补集 / 自动下载」"}
                    Btn {visible:!panel.editing;anchors.horizontalCenter:parent.horizontalCenter;text:"去本地资源";onClicked:panel.browseLocal()}
                }
            }
        }
    }
}
