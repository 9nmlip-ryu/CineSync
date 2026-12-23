#pragma once
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUuid>
#include <functional>

// Per-conversation append-only log. Only a new, accepted message is broadcast
// to UI effects; loading, querying or changing a reaction is side-effect free.
namespace ChatLog {
inline QString token(){return QUuid::createUuid().toString(QUuid::Id128);}
inline bool valid(QString id){
    static const QRegularExpression pattern("^[a-f0-9]{32}$");
    return id.size()==32&&pattern.match(id).hasMatch();
}
inline QString digest(const QStringList &parts){
    return QCryptographicHash::hash(QJsonDocument(QJsonArray::fromStringList(parts)).toJson(QJsonDocument::Compact),
                                    QCryptographicHash::Sha256).toHex();
}
inline QString file(const QString &root,const QStringList &parts){
    if(root.isEmpty())return {};
    return root+"/chat/"+digest(parts)+".jsonl";
}
inline QString clean(QString s){
    // Consume a complete URL before considering drive prefixes such as D:/.
    // Treat quoted paths as a unit (including punctuation in a folder).
    // Decimal version components must not look like file extensions.
    static const QRegularExpression token(QStringLiteral(
        R"rx((?:cinesync|mumble|https?|wss?|tcp)://[^\s<>，。！？；"“”]+|)rx"
        R"rx((?<![A-Za-z0-9])(?:[A-Za-z]:[\\/]|\\\\)(?:(?:(?<=["“「『][A-Za-z]:[\\/])|(?<=["“「『]\\\\))[^\r\n"”」』]+(?=["”」』])|)rx"
        // A file extension ends before sentence punctuation, even if the
        // following comment contains a rating (8/10) or a name (AC/DC).
        R"rx([^\r\n"”」』]*?(?:\.[A-Za-z][A-Za-z0-9]{0,10}(?=\s|[,;!?)），。！？；]|$)(?![^\r\n，。！？；"”:]*[\\/])|)rx"
        // Inside an unquoted name, keep punctuation only when a Windows
        // separator or a filename extension follows in the same path.
        R"rx((?=\s+(?:https?|mumble|cinesync)://|[\r\n"”」』]|[，。！？；](?![^\r\n"”」』:]*?(?:\\|\.[A-Za-z][A-Za-z0-9]{0,10}(?=\s|[,;!?)），。！？；]|$)))|$))))rx"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression link(R"(^https?://)",QRegularExpression::CaseInsensitiveOption);
    QString result;qsizetype from=0;
    auto it=token.globalMatch(s);
    while(it.hasNext()){
        const auto m=it.next();const auto part=m.captured();
        const bool ordinary=link.match(part).hasMatch()&&!part.contains('#')&&!part.contains('?')&&
            !part.contains('@')&&!part.contains("/join/",Qt::CaseInsensitive)&&!part.contains('\\');
        result+=s.mid(from,m.capturedStart()-from);
        result+=ordinary?part:QStringLiteral("[链接或路径已隐藏]");
        from=m.capturedEnd();
    }
    return result+s.mid(from);
}
inline void store(const QString &path,QVariantMap row){
    if(path.isEmpty()||row.value("sessionOnly").toBool()||QFileInfo(path).isSymLink())return;
    QFile f(path);
    if(!QDir().mkpath(QFileInfo(f).absolutePath())||!f.open(QIODevice::ReadWrite|QIODevice::Append)){qWarning("Chat history is not writable");return;}
    if(f.size()){
        if(!f.seek(f.size()-1)){qWarning("Chat tail unavailable");return;}
        auto tail=f.read(1);
        if(tail.isEmpty()||(!tail.endsWith('\n')&&f.write("\n")!=1)){qWarning("Chat separator failed");return;}
    }
    row.remove("peer");
    if(!row.take("image").toString().isEmpty())row["body"]="[图片]";
    for(auto k:{"text","body","quote","movie","name"})if(row.contains(k))row[k]=clean(row.value(k).toString());
    auto line=QJsonDocument::fromVariant(row).toJson(QJsonDocument::Compact)+'\n';
    if(f.write(line)!=line.size()||!f.flush())qWarning("Chat history write failed");
}
inline QVariantList read(const QString &path,QString query={},int limit=200,
                         const std::function<void(const QVariantMap &)> &visit={}){
    QVariantList rows;
    if(path.isEmpty())return rows;
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly))return rows;
    // Read backwards in blocks so opening an old channel never scans its entire history.
    qint64 pos=f.size();
    QByteArray carry;
    QSet<QString> seen;
    while(pos>0&&rows.size()<limit){
        auto count=qMin<qint64>(65536,pos);pos-=count;
        if(!f.seek(pos))break;
        auto lines=(f.read(count)+carry).split('\n');
        carry=pos?lines.takeFirst():QByteArray{};
        if(carry.size()>4*1024*1024)carry.clear();
        for(auto i=lines.crbegin();i!=lines.crend()&&rows.size()<limit;++i){
            if(i->isEmpty())continue;
            auto row=QJsonDocument::fromJson(*i).object().toVariantMap();
            const auto id=row.value("lineId").toString();
            if(!valid(id)||seen.contains(id))continue;
            seen.insert(id);
            if(visit){row["historic"]=true;visit(row);continue;}
            QStringList fields;
            for(auto k:{"name","body","text","date","movie","quote"})fields<<row.value(k).toString();
            if(!query.isEmpty()&&!fields.join(' ').contains(query,Qt::CaseInsensitive))continue;
            row["historic"]=true;rows.prepend(row);
        }
    }
    return rows;
}
inline void stamp(QVariantMap &row){
    const auto now=QDateTime::currentDateTime();
    row["stamp"]=now.toString("HH:mm");row["date"]=now.date().toString(Qt::ISODate);
    row["sentAt"]=now.toMSecsSinceEpoch();
}
inline bool emoji(const QString &value){
    static const QStringList set{"🍿","🍅","😂","😭","😱","👏","❤️","🔥","🎬","🎞️","🥤","👀","🤯","💯","👍","👎","😍","🤣","🥹","🤔","😅","🎉","😮","🙏","😴","🤫","🙈","😡","💔","💐","🥚","☕","🍻","👻","💀","🚀"};
    return set.contains(value);
}
inline bool react(QVariantList &rows,const QString &path,QString id,QString mark,QString actor,QString name,bool mine,bool add,int peer=-3){
    if(!valid(id)||!emoji(mark)||actor.isEmpty())return false;
    for(auto &item:rows){
        auto row=item.toMap();
        if(row["lineId"]!=id||!row.value("shared").toBool()||(peer!=-3&&row["peer"].toInt()!=peer))continue;
        auto groups=row["reactions"].toMap(),group=groups[mark].toMap();
        if(group.contains(actor)==add||(!group.contains(actor)&&group.size()>=64))return false;
        if(add)group[actor]=QVariantMap{{"name",name.left(64)},{"mine",mine}};
        else group.remove(actor);
        if(group.isEmpty())groups.remove(mark);else groups[mark]=group;
        auto order=row["reactionOrder"].toStringList();
        if(!order.contains(mark))order.append(mark);
        row["reactionOrder"]=order;
        row["reactions"]=groups;item=row;store(path,row);return true;
    }
    return false;
}
inline bool has(const QVariantList &rows,const QString &id){
    for(auto it=rows.crbegin();it!=rows.crend();++it)if(it->toMap()["lineId"]==id)return true;
    return false;
}
}
