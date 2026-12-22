import QtQuick
QtObject {
    required property var entries
    readonly property var rows:{
        let result=[]
        for(const entry of entries){
            if(!entry.system){result.push(entry);continue}
            let last=result[result.length-1]
            if(!last?.system){
                last=Object.assign({},entry,{events:[]})
                result.push(last)
            }
            last.events.push(entry)
            last.stamp=entry.stamp
        }
        return result
    }
    function sections(events){
        const buckets=new Map()
        for(const e of events){
            const person=e.userId+"@"+e.serial
            const category=/限制|权限|服务器/.test(e.action)?"limit"+person:
                e.icon==="enter"||e.icon==="leave"?"visit":"audio"
            if(!buckets.has(category))buckets.set(category,new Map())
            let people=buckets.get(category)
            if(!people.has(person))people.set(person,[])
            people.get(person).push(e)
        }
        let parts=[]
        for(const [type,people] of buckets){
            const byText=new Map()
            for(const list of people.values()){
                const last=list[list.length-1],first=list[0]
                const speaker=last.icon.startsWith("speaker")
                const same=list.every(e=>e.icon.startsWith("speaker")===speaker)
                const state=e=>e.icon==="speakerOff"?"关闭扬声器":e.icon==="speaker"?"开启扬声器":e.icon==="mute"?"闭麦":"开麦"
                let action=last.action,brief=action
                if(type==="visit"){
                    action=events.length===1?last.action:last.icon==="enter"?"加入":"离开"
                    if(first.icon!==last.icon)action=last.icon==="enter"?"离开又回来":"来过又离开"
                    brief=action
                }else if(type==="audio"){
                    action=state(last)
                    if(list.length===2&&same)action=state(first)+"又"+action
                    if(list.length>=3){
                        const off=last.icon==="mute"||last.icon==="speakerOff"
                        action="反复开关"+(speaker&&same?"扬声器":"麦")+"，现在"+(off?"关着":"开着")
                    }
                    brief=list.length>1?speaker&&same?"开关扬声器":"开关麦":action
                }
                if(!byText.has(action))byText.set(action,{names:[],icon:last.icon,brief:brief,serial:-1})
                let p=byText.get(action)
                p.names.push(last.who)
                const order=events.lastIndexOf(last)
                if(order>p.serial){p.icon=last.icon;p.serial=order}
            }
            for(const [text,p] of byText){
                const n=p.names.length,total=" 等 "+n+" 人"
                parts.push({icon:p.icon,full:(n>3?p.names.slice(0,2).join("、")+total:p.names.join("、"))+" "+text,
                            small:p.names[0]+(n>1?total:"")+" "+p.brief})
            }
        }
        return parts
    }
}
