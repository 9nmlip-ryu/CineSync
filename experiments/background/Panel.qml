import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
Window {
    id:panel
    required property var test
    property bool measuring:false
    property string report:""
    property var live:({})
    readonly property var names:["纯色（对照）","真实背景","Windows 自带亚克力","真实背景，备用做法","现在的壁纸毛玻璃"]
    width:380;height:Math.min(Screen.desktopAvailableHeight-60,column.implicitHeight+32);visible:true;title:"M&C 背景测试，设置";color:"#151a24"
    x:Math.min(Screen.desktopAvailableWidth-width-8,test.x+test.width+14);y:Math.max(32,test.y)
    onClosing:Qt.quit()
    Component.onCompleted:probe.round(panel,true)
    // measure(seconds): every kind with a still and with a moving window behind it.
    property var rows:[]
    property var plan:[]
    property int step:0
    property real span:7
    property var before:null
    function measure(seconds){
        span=seconds;before={kind:test.kind,behind:test.behind,whole:test.whole,softness:test.softness}
        const list=[]
        for(const b of [1,4])for(const q of [[0,true,0],[1,true,0],[1,false,0],[1,true,2],[3,true,0],[2,true,0],[4,true,0]])list.push({behind:b,kind:q[0],whole:q[1],softness:q[2]})
        plan=list;rows=[];step=0;measuring=true;set();settle.restart()
    }
    function set(){const p=plan[step];test.kind=p.kind;test.behind=p.behind;test.whole=p.whole;test.softness=p.softness}
    function num(v){return v<0?"无":v.toFixed(1)}
    function title(p){return names[p.kind]+(p.kind===1||p.kind===3?(p.whole?"，整个窗口":"，只有侧边栏和标题栏")+(p.softness?"，最柔":""):"")}
    Timer {id:settle;interval:1200;onTriggered:{probe.usage();span_.interval=panel.span*1000;span_.restart()}}
    Timer {
        id:span_
        onTriggered:{
            const u=probe.usage(),p=panel.plan[panel.step]
            panel.rows=panel.rows.concat([{p:p,u:u}])
            if(++panel.step<panel.plan.length){panel.set();settle.restart();return}
            test.kind=before.kind;test.behind=before.behind;test.whole=before.whole;test.softness=before.softness
            let t=probe.system()+"\n窗口 "+test.width+"×"+test.height+"\n单位是百分比，依次是：整台电脑的显卡、系统桌面合成的显卡、本程序的显卡、系统桌面合成的处理器\n"
            for(const b of [1,4]){
                t+="\n"+(b===1?"后面是不动的窗口":"后面是一直在动的窗口（跟“纯色”比，多出来的才是背景用掉的）")+"\n"
                for(const r of rows)if(r.p.behind===b)t+=title(r.p)+"： "+[r.u.gpuAll,r.u.gpuDwm,r.u.gpuSelf,r.u.cpuDwm].map(num).join("  ")+"\n"
            }
            report=t;measuring=false;probe.keep(t)
        }
    }
    Timer {running:!panel.measuring&&!checking;interval:2000;repeat:true;triggeredOnStart:true;onTriggered:panel.live=probe.usage()}
    component Head:Text {color:"#8f9bb0";font.pixelSize:13;Layout.topMargin:8}
    component Pick:RadioButton {
        id:pick;enabled:!panel.measuring;font.pixelSize:14;padding:3;implicitHeight:28
        indicator:Rectangle {
            x:3;anchors.verticalCenter:parent.verticalCenter;width:18;height:18;radius:9;color:"#0d1119";border.color:pick.checked?"#4f9cff":"#4a566b"
            Rectangle {anchors.centerIn:parent;width:10;height:10;radius:5;color:"#4f9cff";visible:pick.checked}
        }
        contentItem:Text {text:pick.text;font:pick.font;color:pick.enabled?"#e8ecf4":"#7d8696";leftPadding:26;verticalAlignment:Text.AlignVCenter}
    }
    component Tick:CheckBox {
        id:tick;enabled:!panel.measuring;font.pixelSize:14;padding:3;implicitHeight:28
        indicator:Rectangle {
            x:3;anchors.verticalCenter:parent.verticalCenter;width:18;height:18;radius:5;color:"#0d1119";border.color:tick.checked?"#4f9cff":"#4a566b"
            Rectangle {anchors.centerIn:parent;width:10;height:10;radius:3;color:"#4f9cff";visible:tick.checked}
        }
        contentItem:Text {text:tick.text;font:tick.font;color:"#e8ecf4";leftPadding:26;verticalAlignment:Text.AlignVCenter}
    }
    ScrollView {
        anchors.fill:parent;anchors.margins:16;contentWidth:availableWidth
        ColumnLayout {
            id:column;width:parent.width;spacing:2
            Head {text:"背景";Layout.topMargin:0}
            Repeater {
                model:[1,3,2,4,0]
                Pick {required property int modelData;text:panel.names[modelData];checked:test.kind===modelData;onClicked:test.kind=modelData}
            }
            Text {visible:!!probe.failure;text:probe.failure;color:"#ff8a80";font.pixelSize:13;wrapMode:Text.Wrap;Layout.fillWidth:true}
            Head {text:"透出多少："+test.show+"%"+(test.kind===2?"（自带亚克力不能调）":"")}
            Slider {Layout.fillWidth:true;from:10;to:50;stepSize:1;value:test.show;enabled:test.kind!==2&&!panel.measuring;onMoved:test.show=Math.round(value)}
            Head {text:"再柔一点（两种“真实背景”有效）"}
            RowLayout {Repeater {model:["一般","更柔","最柔"];Pick {required property int index;required property string modelData;text:modelData;checked:test.softness===index;onClicked:test.softness=index}}}
            Head {text:"透出的范围（两种“真实背景”有效）"}
            RowLayout {
                Pick {text:"整个窗口";checked:test.whole;onClicked:test.whole=true}
                Pick {text:"只有侧边栏和标题栏";checked:!test.whole;onClicked:test.whole=false}
            }
            Tick {text:"最大化时停用，换成纯色";checked:test.restWhenBig;onToggled:test.restWhenBig=checked}
            Head {text:"在窗口后面放一个"}
            GridLayout {
                columns:3;columnSpacing:4;rowSpacing:0
                Repeater {model:["不放","黑窗口","红窗口","白窗口","会动的窗口","条纹窗口"];Pick {required property int index;required property string modelData;text:modelData;checked:test.behind===index;onClicked:test.behind=index}}
            }
            Tick {text:"影片位置放一个播放器替身";checked:test.film;onToggled:test.film=checked}
            Head {text:"占用，每 2 秒更新（%）"}
            Text {
                color:"#e8ecf4";font.pixelSize:14;lineHeight:1.25
                text:"整台电脑的显卡 "+panel.num(panel.live.gpuAll??-1)+"\n系统桌面合成：显卡 "+panel.num(panel.live.gpuDwm??-1)+"，处理器 "+panel.num(panel.live.cpuDwm??-1)+"\n本程序：显卡 "+panel.num(panel.live.gpuSelf??-1)+"，处理器 "+panel.num(panel.live.cpuSelf??-1)
            }
            RowLayout {
                Layout.topMargin:8
                Button {text:panel.measuring?"正在测 "+(panel.step+1)+" / "+panel.plan.length:"自动测一遍（约 2 分钟）";enabled:!panel.measuring;onClicked:panel.measure(7)}
                Button {text:"复制结果";enabled:!!panel.report&&!panel.measuring;onClicked:probe.copy(panel.report)}
            }
            Text {
                Layout.fillWidth:true;wrapMode:Text.Wrap;color:"#8f9bb0";font.pixelSize:12
                text:panel.measuring?"测的时候背景会自己换，请不要动鼠标和窗口。":panel.report?"结果也存成了程序旁边的“测试结果.txt”。":"这个程序只显示一张界面图，不联网，不读其他窗口的内容，关掉就没有了。"
            }
        }
    }
}
