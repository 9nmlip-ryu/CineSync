import QtQuick

// Embedded separately by the desktop and by addons using this SDK.
// Keep ListView, ComboBox and Repeater delegates alive across status updates.
// Only identity/order changes edit the model. Payloads stay in the latest snapshot.
ListModel {
    id:items
    required property var entries
    property string keyField:"id"
    property bool labels:false
    property bool ready:false
    property var byKey:({})
    property var order:[]
    Component.onCompleted:{ready=true;reconcile()}
    onEntriesChanged:if(ready)reconcile()
    function reconcile(){
        const keys=[],rows=Object.create(null)
        for(const entry of entries){
            const key=String(entry[keyField])
            if(rows[key]===undefined)keys.push(key)
            rows[key]=entry
        }
        if(keys.length!==order.length||keys.some((key,i)=>key!==order[i])){
            for(let i=order.length-1;i>=0;--i)
                if(rows[order[i]]===undefined)remove(i)
            // Publish new payloads before insert() creates visible delegates.
            byKey=rows
            // A large reorder (e.g. flipping the sort of a big library) would cost
            // one linear search per row; rebuilding is cheaper then.
            let moved=0
            for(let i=0;i<count&&i<keys.length;++i)if(get(i).rowKey!==keys[i])++moved
            if(moved>64){
                clear()
                for(const key of keys)append({rowKey:key,label:labels?rows[key].name:""})
                order=keys
                return
            }
            for(let i=0;i<keys.length;++i){
                const key=keys[i]
                if(i<count&&get(i).rowKey===key)continue
                let j=i+1
                while(j<count&&get(j).rowKey!==key)++j
                if(j<count)move(j,i,1)
                else insert(i,{rowKey:key,label:labels?rows[key].name:""})
            }
            order=keys
        }else byKey=rows
        if(labels)for(let i=0;i<keys.length;++i){
            const text=rows[keys[i]].name
            if(get(i).label!==text)setProperty(i,"label",text)
        }
    }
}
