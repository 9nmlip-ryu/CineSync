.pragma library
// Web addresses in a message. Only http, https and www count; whatever else a
// message calls a link stays plain text. Punctuation behind an address, Chinese
// included, is not part of it.
const address=/(?:https?:\/\/|www\.)[^\s<>"'，。！？；：、（）【】《》“”‘’…]+/gi

function parts(text){
    const out=[]
    let at=0
    address.lastIndex=0
    for(let m;(m=address.exec(text));){
        let url=m[0]
        for(;;){
            const end=url.slice(-1)
            if(end&&(".,!?;:]}*".includes(end)||end===")"&&url.split(")").length>url.split("(").length))url=url.slice(0,-1)
            else break
        }
        if(!/^(https?:\/\/)?[^\/@]+\.[^\/.]/i.test(url))continue
        if(m.index>at)out.push({text:text.slice(at,m.index)})
        out.push({text:url,href:/^http/i.test(url)?url:"https://"+url})
        at=m.index+url.length
    }
    if(at<text.length)out.push({text:text.slice(at)})
    return out
}
function has(text){return parts(text).some(p=>p.href)}
function plain(text){
    return text.replace(/&/g,"&amp;").replace(/</g,"&lt;").replace(/>/g,"&gt;").replace(/"/g,"&quot;")
}
function rich(text,colour){
    return "<span style=\"white-space:pre-wrap\">"+parts(text).map(p=>{
        const words=plain(p.text).replace(/\r?\n/g,"<br/>")
        return p.href?"<a href=\""+plain(p.href)+"\" style=\"color:"+colour+"\">"+words+"</a>":words
    }).join("")+"</span>"
}
// The last word on what may leave the app.
function allowed(url){return /^https?:\/\/[^\s]+$/i.test(url)}
