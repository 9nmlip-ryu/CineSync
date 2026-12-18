// CineSync adapter of Mumble's OCB2 for legacy Mumble voice datagrams.
// See LICENSE-Mumble.txt and https://github.com/mumble-voip/libmumble/blob/master/src/CryptOCB2.cpp
#include <string.h>
#ifdef _WIN32
#include <mutex>
#include <windows.h>
#include <bcrypt.h>
#define API extern "C" __declspec(dllexport)
#else
#include <openssl/aes.h>
#define API extern "C"
#endif
using Byte=unsigned char;
struct Block {
    Byte v[16];
    Block operator^(const Block& b)const{
        Block tmp;
        for(int i=0;i<16;i++) tmp.v[i]=v[i]^b.v[i];
        return tmp;
    }
    void twice(){
        int carry=v[0]>>7;
        for(int i=0;i<15;i++) v[i]=(v[i]<<1)|(v[i+1]>>7);
        v[15]=(v[15]<<1)^(carry*0x87);
    }
};
struct Crypto {
#ifdef _WIN32
    // Opening a CNG provider is slow (Microsoft recommends caching it) and so is
    // expanding a key, compared with one voice packet. packet() keeps a single
    // instance for the current session key behind a lock.
    BCRYPT_ALG_HANDLE provider=nullptr;
    BCRYPT_KEY_HANDLE aes=nullptr;
    Byte cached[16]={};
    ~Crypto(){if(aes)BCryptDestroyKey(aes); if(provider)BCryptCloseAlgorithmProvider(provider,0);}
    bool init(Byte* key){
        if(aes&&!memcmp(cached,key,16))return true;
        if(aes){BCryptDestroyKey(aes);aes=nullptr;}
        if(!provider&&(BCryptOpenAlgorithmProvider(&provider,BCRYPT_AES_ALGORITHM,NULL,0)
            ||BCryptSetProperty(provider,BCRYPT_CHAINING_MODE,(PUCHAR)BCRYPT_CHAIN_MODE_ECB,sizeof(BCRYPT_CHAIN_MODE_ECB),0))){
            if(provider)BCryptCloseAlgorithmProvider(provider,0);
            provider=nullptr;return false;
        }
        if(BCryptGenerateSymmetricKey(provider,&aes,NULL,0,key,16,0)){aes=nullptr;return false;}
        memcpy(cached,key,16);
        return true;
    }
    bool run(Block x, Block& out,bool dec=false){
        ULONG got=0;
        return !(dec?BCryptDecrypt:BCryptEncrypt)(aes,x.v,16,NULL,NULL,0,out.v,16,&got,0) && got==16;
    }
#else
    AES_KEY enc,dec;
    bool init(Byte* key){return !AES_set_encrypt_key(key,128,&enc)&&!AES_set_decrypt_key(key,128,&dec);}
    bool run(Block x,Block& out,bool decrypt=false){
        if(decrypt)AES_decrypt(x.v,out.v,&dec);else AES_encrypt(x.v,out.v,&enc);
        return true;
    }
#endif
};
API int packet(Byte* key,Byte* nonce,Byte* data,int size,int decrypt,Byte* out,Byte* tag){
    if(size<=0||size>8192)return 0;
#ifdef _WIN32
    // Never destroyed: packet() may still run on another thread while the
    // process exits, and the OS releases CNG handles with the process.
    static std::mutex guard;
    static Crypto& c=*new Crypto;
    std::lock_guard<std::mutex> hold(guard);
#else
    Crypto c;
#endif
    Block delta={},sum={},x={},y={},pad={},iv={};
    memcpy(iv.v,nonce,16);
    if(!c.init(key)||!c.run(iv,delta))return 0;
    const Byte zero[15]={};
    while(size>16){
        memcpy(x.v,data,16);
        if(!decrypt&&size<=32&&!memcmp(x.v,zero,15))x.v[0]^=1;
        delta.twice();
        if(!c.run(x^delta,y,decrypt))return 0;
        y=y^delta;
        sum=sum^(decrypt?y:x);
        memcpy(out,y.v,16);
        data+=16; out+=16; size-=16;
    }
    delta.twice();
    x=delta;x.v[15]^=size*8;
    if(!c.run(x,pad))return 0;
    x=pad;
    memcpy(x.v,data,size);
    for(int i=0;i<size;i++){
        out[i]=x.v[i]^pad.v[i];
        if(decrypt)x.v[i]=out[i];
    }
    if(decrypt&&!memcmp(x.v,delta.v,15))return 0;
    sum=sum^x^delta;
    delta.twice();
    if(!c.run(sum^delta,y))return 0;
    memcpy(tag,y.v,16);
    return 1;
}
