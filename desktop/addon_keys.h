#pragma once
// Native workspace keys are scoped by ID. A v1 signature cannot authorize a v2 module.
inline QByteArray workspaceKey(const QString &id){
#ifdef CINESYNC_ISOLATED
    if(id=="library")return QByteArray::fromHex(CINESYNC_ISOLATED);
#else
    if(id=="library")return QByteArray::fromHex("ed266369cd6fdad07deb2829b32052d6caa9d7f1cfcc3a3abd3e3ea22d838937");
#endif
    return {};
}

// Preinstalled workspaces may use a host-approved feed. A package cannot
// supply its own network endpoint or opt a locally loaded module in.
inline QString workspaceFeed(const QString &id){
    #ifndef CINESYNC_ISOLATED
    if(id=="library")return QStringLiteral("https://raw.githubusercontent.com/9nmlip-ryu/CineSync/modules/win-x64/native/library.json");
    #endif
    return {};
}
