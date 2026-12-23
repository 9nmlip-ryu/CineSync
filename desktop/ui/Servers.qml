pragma Singleton
import QtQuick
// Saved Mumble servers: one order and one way to say when a server was used.
QtObject {
    // Newest first. Servers without a time keep their order behind the others,
    // but the one marked as the last one leads them.
    function sorted(list,sync){
        const mark=sync&&list.some(p=>p.syncRecent)?"syncRecent":"recent"
        return list.map((p,i)=>({p,i,t:used(p,sync)}))
            .sort((a,b)=>b.t-a.t||(a.t?0:Number(b.p[mark])-Number(a.p[mark]))||a.i-b.i).map(q=>q.p)
    }
    function used(p,sync){return Number(sync&&p.syncUsedAt||p.usedAt)||0}
    function when(seconds,now){
        if(!(seconds>0))return ""
        const then=new Date(seconds*1000),day=d=>Math.round(Date.UTC(d.getFullYear(),d.getMonth(),d.getDate())/864e5)
        const at=now||new Date(),ago=day(at)-day(then)
        if(ago<=0)return "今天"
        if(ago===1)return "昨天"
        if(ago<7)return ago+" 天前"
        if(ago<14)return "上周"
        return then.getFullYear()===at.getFullYear()?(then.getMonth()+1)+" 月 "+then.getDate()+" 日":
            then.getFullYear()+" 年 "+(then.getMonth()+1)+" 月"
    }
    // The address is not said twice, the usual port not at all.
    function place(p,channel){
        const odd=Number(p.port)!==64738
        return [p.address!==p.title||odd?p.address+(odd?":"+p.port:""):"",channel?"上次 "+channel:""].filter(Boolean).join(" · ")
    }
    function initial(p){return (Array.from((p?.title||"").trim())[0]||"").toUpperCase()}
}
