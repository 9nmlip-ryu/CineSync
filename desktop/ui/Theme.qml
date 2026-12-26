pragma Singleton
import QtQuick
QtObject {
    // Use the transport's identity only in a verified shared Mumble channel.
    function roomIdentity(member,room,talk){
        if(!member?.uid)return member
        if(room?.mumble&&talk?.connected&&!talk.guard&&!talk.moving&&
           room.mumbleChannel===talk.channel&&/^s\d+$/.test(member.uid)){
            const found=talk.members?.find(p=>p.id===Number(member.uid.slice(1)))
            if(found)return found
        }
        // Direct rooms have a different roster. Never borrow voice identity by nickname.
        return Object.assign({},member,{avatarText:desk.avatarLetter(member.name||"",(room?.members||[]).map(p=>p.name||"")),mine:member.uid===room?.me})
    }
    function avatarText(person,talk){
        if(person?.avatarText)return person.avatarText
        return desk.avatarLetter(person?.note||person?.name||"",[])
    }
    function avatarColor(person,talk){
        if(person?.id===undefined)return person?.mine||person?.host?deep:"#155c5d"
        return person.id===talk?.session?deep:
            ["#396a68","#466089","#695386","#466089","#396a68","#665986","#795838","#396988"][Math.abs(Number(person.id))%8]||deep
    }
    // The ring and its trace use the same session colour, including for photo avatars.
    // Keep the local accent and the resting avatar colours independent of speech.
    readonly property var speakerInks:day
        ? ["#138277","#147aa4","#7053bc","#008476","#a96915","#935499","#aa6813","#4772a5"]
        : ["#69d2b4","#60c6eb","#bc9dff","#51dfc3","#ffc066","#de9fe0","#eda16c","#95abea"]
    function speakerInk(id,self){
        if(id===self)return day?deep:accent
        const index=Math.abs(Number(id))
        const base=Qt.color(speakerInks[index%speakerInks.length])
        const cycle=Math.floor(index/speakerInks.length)
        return cycle?Qt.hsla((base.hslHue+cycle*.382)%1,base.hslSaturation,base.hslLightness,1):base
    }
    readonly property int fast:still?0:105
    readonly property int motion:still?0:165
    readonly property int layoutMotion:still?0:205
    property int revision:0
    readonly property var listener:Connections {
        target:desk
        function onUpdated(){Theme.revision++}
    }
    function option(name,fallback){
        let rev=revision,key=desk.preferenceText("hall/"+name)
        return key===""?fallback:Number(key)
    }
    function rgb(name,fallback){return "#"+("000000"+option(name,fallback).toString(16)).slice(-6)}
    readonly property int shape:option("shape",1)
    // Hall style: 0 简约, 1 写实, 2 弧形 (default). The arc only changes the drawing;
    // spatial audio still uses rows and columns.
    readonly property int hallStyle:option("style",2)
    readonly property bool realistic:hallStyle===1
    readonly property bool arcHall:hallStyle===2
    readonly property int radius:option("radius",19)
    readonly property int glow:option("glow",78)
    readonly property int curve:option("curve",31)
    readonly property color seat:rgb("seat",0x87909e)
    function mix(a,b,n) {
        let u=Qt.color(a),v=Qt.color(b)
        return Qt.rgba(u.r+(v.r-u.r)*n,u.g+(v.g-u.g)*n,u.b+(v.b-u.b)*n,u.a+(v.a-u.a)*n)
    }
    function luminance(c) {
        c=Qt.color(c)
        function l(v){return v<.04045?v/12.92:Math.pow((v+.055)/1.055,2.4)}
        return .2126*l(c.r)+.7152*l(c.g)+.0722*l(c.b)
    }
    function contrast(a,b) {
        let x=luminance(a)+.05,y=luminance(b)+.05
        return Math.max(x,y)/Math.min(x,y)
    }
    function legible(s,b,ratio){
        const dest=contrast("white",b)>contrast("black",b)?"white":"black"
        let v=Qt.color(s)
        for(let i=1;i<=40&&contrast(v,b)<ratio;++i)v=mix(s,dest,i/40)
        return v
    }
    // A drag previews the palette without touching preferences or rebuilding native dialogs.
    property var draft:null
    readonly property var colors:draft||desk.themeColors
    readonly property int scheme:colors.scheme??(desk.light?1:0)
    readonly property color baseSurface:colors.baseSurface||"#18283b"
    readonly property bool personal:scheme===2
    function mode(n){draft=null;desk.setInterface(n,baseSurface.toString(),colors.base)}
    function restore(){draft=null;desk.resetColors()}
    readonly property bool customScreen:option("screen",-1)>=0
    readonly property color screenColor:customScreen?rgb("screen",0):colors.screen
    readonly property color screenGlow:customScreen?screenColor:colors.glow
    readonly property color brandText:colors.ink
    readonly property color onBrand:brandText
    readonly property color bright:colors.hover
    readonly property color deep:colors.deep
    readonly property bool day: colors.day??desk.light
    readonly property color brand: colors.brand
    readonly property color bg: personal?colors.bg:(day ? "#f3f5f8" : "#0c1016")
    readonly property color side: personal?colors.side:(day ? "#eceff3" : "#10141b")
    readonly property color card: personal?colors.card:(day ? "#ffffff" : "#151a24")
    readonly property color stroke: personal?colors.stroke:(day ? "#d3dae3" : "#2a2f3a")
    readonly property color field: personal?colors.field:(day ? "#f1f4f7" : "#0b0d11")
    readonly property color line: personal?colors.line:(day ? "#d8dee6" : "#232833")
    readonly property color btn: personal?colors.button:(day ? "#e9edf2" : "#1f232c")
    readonly property color edge: personal?colors.border:(day ? "#c9d1dc" : "#343a46")
    readonly property color hover: personal?colors.buttonHover:(day ? "#e1e6ed" : "#272c36")
    readonly property color selected: colors.selected
    readonly property color accent: colors.accent
    readonly property color ink: personal?colors.text:(day ? "#1c2534" : "#eef1f6")
    readonly property color dim: personal?colors.dim:(day ? "#536073" : "#9aa3b2")
    readonly property color green: personal?colors.green:(day ? "#08784d" : "#5fd69a")
    readonly property color whisper: personal?colors.whisper:(day ? "#7357d6" : "#a98bff")
    readonly property color greenSoft: personal?colors.greenSoft:(day ? "#e1f2e9" : "#192d26")
    readonly property color dangerBg: personal?colors.dangerBg:(day ? "#fce5e8" : "#331c1f")
    readonly property color dangerInk: personal?colors.red:(day ? "#ac2734" : "#ff8a8a")
    readonly property color red: personal?colors.red:(day ? "#b5323e" : "#ff9386")
    readonly property color outline: colors.outline
    // The logo: green for voice, blue for watching, in the set that shows better
    // on the surface it stands on. The person may choose one colour instead.
    readonly property int logoTint:{let rev=revision;return Number(desk.preferenceText("ui/logoTint"))}
    readonly property string logoMono:{let rev=revision;return desk.preferenceText("ui/logoMono")}
    function logoPair(surface){
        const dark=["#3fcf8e","#4f9cff","#48b7c4"],light=["#18a866","#2f7ae5","#2391a6"]
        const least=set=>Math.min(contrast(set[0],surface),contrast(set[1],surface))
        return least(dark)>=least(light)?dark:light
    }
    function logoColors(surface){
        const ink=contrast("#f4f6fa",surface)>=contrast("#14181f",surface)?"#f4f6fa":"#14181f",set=logoPair(surface)
        if(!logoTint)return {green:set[0],blue:set[1],blend:set[2],ink:ink}
        const one=logoMono||ink
        if(logoTint===1)return {green:one,blue:one,blend:one,ink:ink}
        const pale=set[0]==="#3fcf8e",a=mix(one,"white",pale?.5:.18),b=mix(one,"black",pale?0:.38)
        return {green:a,blue:b,blend:mix(a,b,.5),ink:ink}
    }
    // The voice line and the two rings between the cards always keep the two colours.
    // Sign.qml: green ring with three bars, blue ring with a play key.
    readonly property color logoGreen:logoPair(card)[0]
    readonly property color logoBlue:logoPair(card)[1]
    // The ground of the main window: what stands behind it shines through (backdrop.h),
    // or soft light (ground.h). The main window reports the spot that is hardest to read
    // on, `cover`, how far the soft light covers the rest, and `calm`, how far the lights
    // are out for a film.
    readonly property bool wantsGlass:{let rev=revision;return Number(desk.preferenceText("ui/ground"))!==1}
    readonly property int glassShow:{let rev=revision;return Number(desk.preferenceText("ui/groundShow"))||30}
    readonly property int glassSoft:{let rev=revision;const text=desk.preferenceText("ui/groundSoft");return text===""?1:Number(text)}
    readonly property bool glass:wantsGlass&&!!desk.backdrop?.able
    // The banner of the film that is on as the ground. Until somebody chooses, it goes with
    // the see-through ground and is as soft as that.
    readonly property bool banner:{let rev=revision;const text=desk.preferenceText("hall/banner");return text===""?wantsGlass:Number(text)===1}
    readonly property int bannerSoft:{let rev=revision;const text=desk.preferenceText("hall/bannerSoft");return text===""?glassSoft:Number(text)}
    property color groundExtreme:bg
    property real cover:1
    property real calm:0
    // Lights out while a film plays in the window: a setting of its own, off at first,
    // and how bright the surroundings stay.
    readonly property bool dusk:{let rev=revision;return desk.setting("hallDusk")}
    readonly property real duskLight:{let rev=revision;return (Number(desk.preferenceText("hall/dusk"))||30)/100}
    readonly property real clear:1-cover
    function over(c,strength){c=Qt.color(c);return Qt.rgba(c.r,c.g,c.b,1-(1-strength)*clear)}
    // Cards that stand on the ground, and the bars around them.
    readonly property color sheet:over(personal||day?card:mix("#11151e",card,cover),day?.74:.66)
    readonly property color veil:day?Qt.rgba(0,0,0,.028):mix(Qt.rgba(8/255,10/255,15/255,.22),Qt.rgba(110/255,125/255,160/255,.045),cover)
    // Grey text and signs that stand on the ground itself.
    readonly property color bareDim:legible(dim,groundExtreme,4.5)
    readonly property color bareOff:legible(day?"#7b8594":"#7d8696",groundExtreme,3+1.5*clear)
    readonly property color off:legible(day?"#7b8594":"#7d8696",card,3)
    readonly property bool railNames:{let rev=revision;return Number(desk.preferenceText("ui/railNames"))===1}
    readonly property color exitRed:"#c42b1c"
    readonly property color exitRedDown:"#b2281a"
    readonly property color bubble: personal?colors.button:(day ? "#e9edf2" : "#1f232c")
    readonly property color segment: personal?colors.field:(day ? "#e6eaf0" : "#0b0d11")
    readonly property color checked: personal?colors.checked:(day ? "#ffffff" : "#262b35")
    // Shared scale for the whole interface: use these instead of new literal values.
    readonly property int textCaption:12
    readonly property int textSmall:13
    readonly property int textBody:14
    readonly property int textSubtitle:15
    readonly property int textTitle:18
    readonly property int textHeading:22
    readonly property int cornerSmall:6
    readonly property int cornerControl:10
    readonly property int cornerCard:16
    readonly property int controlSmall:28
    readonly property int controlRegular:32
    readonly property int controlLarge:40
    // Motion. Springs keep their velocity when a new target arrives mid-way, so quick
    // repeated toggles flow on instead of restarting. Windows "显示动画" off: no motion.
    readonly property bool still:typeof desk!=="undefined"&&!!desk.reduceMotion&&desk.reduceMotion()
    readonly property real springSnappy:19      // presses, switches, indicators
    readonly property real dampSnappy:.78
    readonly property real springSmooth:14    // panels, columns, pages
    readonly property real dampSmooth:.70
    readonly property real springGentle:11      // large layout changes
    readonly property real dampGentle:.62
    function bundledGlyph(key) {
        return key && typeof paths[key] === "string" ? key : ""
    }
    // What the reaction menus offer before anyone has reacted.
    readonly property var usualMarks: ["👍","❤️","😂","😮","👏","🍿"]
    readonly property var paths: ({
    "up":"M6 15L12 9L18 15",
    "undo":"M4 5v6h6 M4 11a8.5 8.5 0 1 1 1.5 6",
    "palette":"M12 3a9 9 0 1 0 0 18h1a2 2 0 0 0 2-2q0-1-1-2a2 2 0 0 1 1.5-3H18q3 0 3-3a9 9 0 0 0-9-8 M7 12h.3 M10 8h.3 M15 8h.3",
    "drops":"M3 7h6 M14 7h7 M3 17h11 M19 17h2 M14 7a2.5 2.5 0 1 1-5 0a2.5 2.5 0 0 1 5 0 M19 17a2.5 2.5 0 1 1-5 0a2.5 2.5 0 0 1 5 0",
    "power":"M12 2v10 M6 5a9 9 0 1 0 12 0",
    "swap":"M3 7h17l-4-4 M21 17H4l4 4",
    "signal":"M4 19v-2 M9 19v-6 M14 19V9 M19 19V5",
    "lock":"M5 10h14v11H5z M8 10V7a4 4 0 0 1 8 0v3 M12 14v3",
    "trash":"M3 6h18 M9 6V3h6v3 M6 6l1 15h10l1-15 M10 10v7 M14 10v7",
    "monitor":"M3 4h18v13H3z M12 17v4 M7 21h10",
    "importFile":"M12 3v12 M7 10l5 5 5-5 M4 15v5h16v-5",
    "game":"M8 6h8q4 0 5 7l1 5q0 4-5-1l-2-2H9l-2 2q-5 5-5 1l1-5q1-7 5-7 M6 11h4 M8 9v4 M16 10h.2 M18 12h.2",
    "route": "M8 5h9.5a3.5 3.5 0 0 1 0 7h-11a3.5 3.5 0 0 0 0 7H16 M8 5a2.5 2.5 0 1 1-5 0 2.5 2.5 0 1 1 5 0 M21 19a2.5 2.5 0 1 1-5 0 2.5 2.5 0 1 1 5 0",
    "enter": "M14 4h5a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2h-5 M3 12h11 M9 7l5 5-5 5",
    "leave": "M10 4H5a2 2 0 0 0-2 2v12a2 2 0 0 0 2 2h5 M10 12h11 M16 7l5 5-5 5",
    "keyboard": "M3 5h18v14H3z M7 9h.3 M10 9h.3 M13 9h.3 M16 9h.3 M7 12h.3 M10 12h.3 M13 12h.3 M16 12h.3 M9 15h6",
    "browser": "M5 4h14a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2 M3 9h18 M6 6.5h.1 M9 6.5h.1",
    "network": "M3 9q9-9 18 0 M6 12.5q6-6 12 0 M9 16q3-3 6 0 M12 19h.1",
    "voice": "M5.6 8.7v6.2 M12 4.2v15.6 M18.4 7.4v9.2",
    "test": "M9 3h6 M10 3v6l-6 10q-1 2 2 2h12q3 0 2-2L14 9V3 M8 14h8",
    "info": "M21 12a9 9 0 1 0-18 0 9 9 0 1 0 18 0 M12 11v5 M12 8h.1",
    "bell": "M5 12V9a7 7 0 0 1 14 0v3l2 5H3z M10 20q2 3 4 0",
    "plus": "M12 5v14 M5 12h14",
    "home": "M3 11l9-8 9 8 M5 9.5V20h14V9.5 M10 20v-6h4v6",
    "minimize": "M4 12h16",
    "maximize": "M5 5h14v14H5z",
    "theater": "M2 5h20v12H2z M7 20h10",
    "fullscreen": "M4 9V4h5 M15 4h5v5 M20 15v5h-5 M9 20H4v-5",
    "sidebar": "M6 4.5h12a3 3 0 0 1 3 3v9a3 3 0 0 1-3 3H6a3 3 0 0 1-3-3v-9a3 3 0 0 1 3-3z M8 8.5v7",
    "goBack": "M14.5 6l-6 6 6 6",
    "goForward": "M9.5 6l6 6-6 6",
    "shrink": "M5 4h4a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2z M21 12h-6 M18 9l-3 3 3 3",
    "widen": "M5 4h4a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2z M15 12h6 M18 9l3 3-3 3",
    "chat": "M5 3h14a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H10l-6 4v-4a2 2 0 0 1-1-2V5a2 2 0 0 1 2-2 M7 8h10 M7 12h6",
    "talk": "M2 11v2 M6 8v8 M10 4v16 M14 7v10 M18 9v6 M22 11v2",
    "person": "M12 11.5a4 4 0 1 0 0-8 4 4 0 0 0 0 8 M4.5 20.5a7.5 6.5 0 0 1 15 0",
    "users": "M15 20v-2a5 5 0 0 0-5-5H7a5 5 0 0 0-5 5v2 M12 7a3.5 3.5 0 1 1-7 0 3.5 3.5 0 1 1 7 0 M19 8v8 M15 12h8",
    "layout": "M4 3h16q1 0 1 1v16q0 1-1 1H4q-1 0-1-1V4q0-1 1-1 M3 9h18 M14 9v12",
    "settings": "M9 3l1-1h4l1 3 2 1 3-.5 2 4-2 2v2l2 2-2 4-3-.5-2 1-1 3h-4l-1-3-2-1-3 .5-2-4 2-2v-2l-2-2 2-4 3 .5 2-1z M15.5 12a3.5 3.5 0 1 1-7 0 3.5 3.5 0 1 1 7 0",
    "mic": "M9 5a3 3 0 0 1 6 0v6a3 3 0 0 1-6 0z M5 10v1a7 7 0 0 0 14 0v-1 M12 18v4 M9 22h6",
    "mute": "M9 5a3 3 0 0 1 6 0v6 M5 10v1a7 7 0 0 0 12 5 M19 12v-2 M12 18v4 M9 22h6 M3 3l18 18",
    "head": "M3 17v-5a9 9 0 0 1 18 0v5 M3 13h4v8H5q-2 0-2-2z M21 13h-4v8h2q2 0 2-2z",
    "speaker": "M3 9h4l5-4v14l-5-4H3z M16 8q4 4 0 8 M19 5q7 7 0 14",
    "speakerOff": "M3 9h4l5-4v14l-5-4H3z M16 9l6 6 M22 9l-6 6",
    "image": "M5 3h14a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2 M3 17l6-6 6 6 M13 15l3-3 5 5 M17 8a1.5 1.5 0 1 1-3 0 1.5 1.5 0 1 1 3 0",
    "chatStyle": "M3 6h4m4 0h10M3 12h10m4 0h4M3 18h3m4 0h11M7 6a2 2 0 1 0 4 0 2 2 0 1 0-4 0M13 12a2 2 0 1 0 4 0 2 2 0 1 0-4 0M6 18a2 2 0 1 0 4 0 2 2 0 1 0-4 0",
    "chatFind": "M18 10a8 8 0 1 1-16 0 8 8 0 0 1 16 0M16 16l6 6",
    "chatSmile": "M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M8 10v.5M16 10v.5M8 15q4 4 8 0",
    "chatReply": "M10 5L3 12l7 7v-5q9 0 11 5-1-11-11-10Z",
    "send": "M2 10l20-8-8 20-4-8z M10 14L22 2",
    "calendar":"M4 5h16v16H4z M4 10h16 M8 3v4 M16 3v4 M8 14h.1 M12 14h.1 M16 14h.1 M8 17h.1 M12 17h.1 M16 17h.1",
    "archive": "M3 4h18v5H3z M5 9v11h14V9 M9.5 13h5",
    "clock": "M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0 M12 6v6l4 2",
    "align": "M3 10v4 M7 6v12 M12 2v20 M17 7v10 M21 10v4",
    "back": "M6 2L2 6l4 4 M2 6h11a8 8 0 1 1-8 10",
    "next": "M18 2l4 4-4 4 M22 6H11a8 8 0 1 0 8 10",
    "pause": "M8.5 5v14 M15.5 5v14",
    "play": "M7 4l13 8-13 8z",
    "check": "M5 12.5l4.5 4.5L19 7.5",
    "down": "M6 9l6 6 6-6",
    "right": "M9 6l6 6-6 6",
    "left": "M15 6l-6 6 6 6",
    "close": "M6 6l12 12 M6 18L18 6",
    "drag": "M4 6h16 M4 12h16 M4 18h16",
    "more": "M4 12h1 M11 12h1 M18 12h1",
    "copy": "M8 8h13v13H8z M16 5V3H3v13h2",
    "camera": "M3 7h4l2-3h6l2 3h4v13H3z M16 13a4 4 0 1 1-8 0 4 4 0 1 1 8 0",
    "library": "M2 4h5v16H2z M10 4h3v16h-3z M16 5l3-1 3 15-3 1z",
    "film": "M3 11h18v10H3z M3 11L2 6l18-4 1 5z M7 5l4 4 M14 4l4 4",
    "restore": "M4 8h12v12H4z M8 8V4h12v12h-4",
    "deaf": "M3 17v-5a9 9 0 0 1 18 0v5 M3 13h4v8H5q-2 0-2-2z M21 13h-4v8h2q2 0 2-2z M3 3l18 18"
})
}
