#pragma once
#include <algorithm>
#include <string>
#include <string_view>

// A tracker can be shared across representations of the same torrent only
// when its entire address is a conventional public announce endpoint.
namespace transfer_policy {
inline std::string publicTracker(std::string_view raw){
    if(raw.empty()||raw.size()>512)return {};
    auto sep=raw.find("://");
    if(sep==raw.npos)return {};
    const auto slash=raw.find('/',sep+3);
    if(slash!=raw.npos&&raw.substr(slash)!="/"&&raw.substr(slash)!="/announce")return {};
    std::string address(raw.substr(0,slash));
    for(auto &c:address)if(c>='A'&&c<='Z')c+=('a'-'A');
    const auto scheme=address.substr(0,sep);
    if(scheme!="udp"&&scheme!="http"&&scheme!="https")return {};
    auto host=std::string_view(address).substr(sep+3);
    if(host.empty())return {};
    const auto port=host.rfind(':');
    if(port!=host.npos&&host.back()!=']'){
        auto number=host.substr(port+1);
        if(number.empty()||number.size()>5||number.find_first_not_of("0123456789")!=number.npos)return {};
        const auto value=std::stoi(std::string(number));
        if(!value||value>65535)return {};
        host=host.substr(0,port);
    }
    if(host.empty())return {};
    if(host.front()=='['&&host.back()==']'){
        const auto ip=host.substr(1,host.size()-2);
        if(ip.find(':')==ip.npos||ip.find_first_not_of("abcdef0123456789:.")!=ip.npos)return {};
    }else if(host.front()=='.'||host.back()=='.'||host.find("..")!=host.npos||
             host.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-.")!=host.npos)return {};
    if(slash!=raw.npos)address+=raw.substr(slash);
    return address;
}
}
