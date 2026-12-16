#pragma once
#include <QByteArray>
#include <windows.h>
#include <wincrypt.h>

inline QByteArray vault(QByteArray plain,bool unlock=false){
    if(plain.isEmpty())return {};
    DATA_BLOB in{DWORD(plain.size()),reinterpret_cast<BYTE*>(plain.data())},out{};
    BOOL ok=unlock?CryptUnprotectData(&in,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out):
                   CryptProtectData(&in,L"CineSync",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out);
    if(!ok)return {};
    QByteArray result(reinterpret_cast<const char*>(out.pbData),out.cbData);
    SecureZeroMemory(out.pbData,out.cbData);LocalFree(out.pbData);return result;
}
