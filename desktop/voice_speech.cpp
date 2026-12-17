#include "voice.h"
#include <windows.h>
#include <sapi.h>
#include <wrl/client.h>
// Called on the GUI thread. An empty string cancels any queued speech.
void Voice::readAloud(QString message){
    static Microsoft::WRL::ComPtr<ISpVoice> engine;
    if(message.isEmpty()){
        if(engine){engine->Speak(nullptr,SPF_PURGEBEFORESPEAK,nullptr);engine.Reset();}
        return;
    }
    if(!engine&&FAILED(CoCreateInstance(CLSID_SpVoice,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&engine))))return;
    engine->Speak(reinterpret_cast<const wchar_t*>(message.utf16()),SPF_ASYNC|SPF_IS_NOT_XML|SPF_PURGEBEFORESPEAK,nullptr);
}
