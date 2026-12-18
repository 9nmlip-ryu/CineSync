#pragma once
#include <libtorrent/kademlia/dht_state.hpp>
#include <nlohmann/json.hpp>
#include <chrono>
#include <set>

// Only recent public routing contacts are shared across workers. Neither
// session identities, info hashes nor a torrent's peer list belong here.
namespace routing {
using Json=nlohmann::json;
using State=lt::dht::dht_state;
constexpr size_t maxContacts=48;
inline bool usable(const lt::udp::endpoint &node) {
    const auto a=node.address();
    if(!node.port()||a.is_multicast()||a.is_unspecified()||a.is_loopback())return false;
    if(a.is_v6()){
        const auto b=a.to_v6().to_bytes();
        return !a.to_v6().scope_id() && (b[0]&0xe0)==0x20
            && !(b[0]==0x20 && b[1]==1 && b[2]==0x0d && b[3]==0xb8);
    }
    const auto b=a.to_v4().to_bytes();
    return b[0]!=0 && b[0]!=10 && b[0]!=127 && b[0]<224
        && !(b[0]==169&&b[1]==254) && !(b[0]==172&&b[1]>=16&&b[1]<32)
        && !(b[0]==192&&(b[1]==168||b[1]==0))
        && !(b[0]==100&&b[1]>=64&&b[1]<=127)
        && !(b[0]==198&&(b[1]==18||b[1]==19||b[1]==51))
        && !(b[0]==203&&b[1]==0&&b[2]==113);
}
inline std::int64_t timestamp() {
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
inline Json encode(const State &state) {
    auto entries=Json::array();
    for(auto list:{&state.nodes,&state.nodes6}){
        size_t n=0;
        for(const auto &node:*list) {
            if(!usable(node))continue;
            entries.push_back({node.address().to_string(),node.port()});
            if(++n==maxContacts)break;
        }
    }
    return {{"saved",timestamp()},{"nodes",std::move(entries)}};
}
inline State decode(const std::string &bytes) {
    State state;
    try {
        if(bytes.size()>8192)return {};
        const auto data=Json::parse(bytes);
        auto saved=data.at("saved").get<std::int64_t>();
        auto now=timestamp();
        if(saved>now||saved<now-86400)return {};
        const auto &nodes=data.at("nodes");
        if(!nodes.is_array()||nodes.size()>2*maxContacts)return {};
        std::set<lt::udp::endpoint> seen;
        for(const auto &entry:nodes) {
            if(!entry.is_array()||entry.size()!=2||!entry.at(1).is_number_unsigned())continue;
            auto port=entry.at(1).get<std::uint64_t>();
            if(!port||port>65535)continue;
            lt::error_code ec;
            auto addr=lt::make_address(entry.at(0).get<std::string>(),ec);
            if(ec)continue;
            lt::udp::endpoint node(addr,static_cast<unsigned short>(port));
            auto &dest=addr.is_v6()?state.nodes6:state.nodes;
            if(dest.size()<maxContacts&&usable(node)&&seen.insert(node).second)dest.push_back(node);
        }
    }catch(const std::exception &){return {};}
    return state;
}
}
