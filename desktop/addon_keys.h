#pragma once
// Native workspace keys are scoped by ID. A v1 signature cannot authorize a v2 module.
inline QByteArray workspaceKey(const QString &id){
    if(id=="library")return QByteArray::fromHex("ed266369cd6fdad07deb2829b32052d6caa9d7f1cfcc3a3abd3e3ea22d838937");
    return {};
}
