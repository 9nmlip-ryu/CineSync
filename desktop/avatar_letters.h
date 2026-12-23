#pragma once
#include <QHash>
#include <QList>
#include <QStringList>

// One character stands for a person on every portrait: the first letter or digit of
// the name, or the first one that tells this person apart when the same group holds
// several names with the same beginning. Voice::info() asks for a whole channel, the
// interface (Desktop::avatarLetter) for the members of a room without voice.
namespace Avatar {
using Core=QList<char32_t>;
inline Core core(const QString &label){
    Core letters,rest;
    for(char32_t c:label.trimmed().toUcs4()){
        c=QChar::toUpper(c);
        (QChar::isLetterOrNumber(c)?letters:rest)<<c;
    }
    return letters.isEmpty()?rest.mid(0,1):letters;
}
inline QString text(char32_t c){return QString::fromUcs4(&c,1);}
// The members of one group, by id. Equal names keep the same letter; their colours differ.
template<class Id> QHash<Id,QString> letters(const QHash<Id,QString> &group){
    QHash<Id,Core> names;
    QHash<char32_t,int> starts;
    QHash<char32_t,QList<Core>> alike;
    for(auto it=group.cbegin();it!=group.cend();++it){
        const auto name=core(it.value());names[it.key()]=name;
        if(name.isEmpty())continue;
        ++starts[name[0]];
        auto &same=alike[name[0]];
        if(!same.contains(name))same<<name;
    }
    QHash<Id,QString> result;
    for(auto it=names.cbegin();it!=names.cend();++it){
        const auto &name=it.value();
        if(name.isEmpty()){result[it.key()]=QStringLiteral("?");continue;}
        const auto &rivals=alike[name[0]];
        // Best: nobody else has it there, and it starts no other name. Then without the
        // second condition. Then anything that at least one of the others does not share.
        char32_t own=0,near=0,some=0;
        for(qsizetype at=1;rivals.size()>1&&at<name.size()&&!own;++at){
            qsizetype shared=0;
            for(const auto &other:rivals)if(other!=name&&at<other.size()&&other[at]==name[at])++shared;
            if(!shared&&!starts.contains(name[at]))own=name[at];
            if(!shared&&!near)near=name[at];
            if(shared<rivals.size()-1&&!some)some=name[at];
        }
        result[it.key()]=text(own?own:near?near:some?some:name[0]);
    }
    return result;
}
inline QString letter(const QString &name,const QStringList &names){
    QHash<int,QString> group{{-1,name}};
    for(int i=0;i<names.size();++i)group[i]=names[i];
    return letters(group).value(-1);
}
}
