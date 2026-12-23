/* One task per child. UTF-8 JSON on inherited pipes, no shell or listening RPC port. */
#include <libtorrent/session.hpp>
#include <libtorrent/session_stats.hpp>
#include <libtorrent/ip_filter.hpp>
#include "discovery.h"
#include "dht_cache.h"
#include <libtorrent/posix_disk_io.hpp>
#include <libtorrent/pread_disk_io.hpp>
#include "policy.h"
#include "public_tracker.h"
#include <deque>
#include <string_view>
#include <libtorrent/torrent_info.hpp>
#include <libtorrent/load_torrent.hpp>
#include <libtorrent/magnet_uri.hpp>
#include <libtorrent/alert_types.hpp>
#include <libtorrent/read_resume_data.hpp>
#include <libtorrent/write_resume_data.hpp>
#include <nlohmann/json.hpp>
#ifdef _WIN32
#include <windows.h>
#else
#include <poll.h>
#include <unistd.h>
#endif
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <chrono>
#include <thread>
#include <optional>

using json=nlohmann::json;
using namespace std::chrono_literals;
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
static fs::path utf8Path(const std::string &text) {
    return fs::path(std::u8string(text.begin(),text.end()));
}

static void report(const json &obj) {
    std::cout<<obj.dump(-1,' ',false,json::error_handler_t::replace)<<'\n'<<std::flush;
}
static std::optional<json> input() {
    static std::string buffer;
#ifdef _WIN32
    auto pipe=GetStdHandle(STD_INPUT_HANDLE);
#endif
    for (;;) {
        auto end=buffer.find('\n');
        if (end!=std::string::npos) {
            auto msg=json::parse(buffer.begin(),buffer.begin()+end);
            buffer.erase(0,end+1);
            return msg;
        }
#ifdef _WIN32
        DWORD available=0,n=0;
        if (!PeekNamedPipe(pipe,nullptr,0,nullptr,&available,nullptr)) return json{{"stop",true}};
        if (!available) return {};
        char block[16384];
        if (!ReadFile(pipe,block,std::min<DWORD>(sizeof(block),available),&n,nullptr) || !n)
            return json{{"stop",true}};
#else
        pollfd fd{STDIN_FILENO,POLLIN,0};
        auto ready=::poll(&fd,1,0);
        if(!ready||(ready<0&&errno==EINTR))return {};
        char block[16384];
        auto n=::read(STDIN_FILENO,block,sizeof block);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return json{{"stop",true}};
#endif
        buffer.append(block,n);
        if (buffer.size()>2*1024*1024) throw std::runtime_error("任务参数过长");
    }
}
static std::string read(const fs::path &file) {
    std::ifstream stream(file,std::ios::binary);
    if (!stream || fs::file_size(file)>32*1024*1024) throw std::runtime_error("无法读取种子或任务状态");
    return {std::istreambuf_iterator<char>(stream),{}};
}
static void store(const fs::path &file,const char *bytes,std::size_t length,fs::path temp={}) {
    if(temp.empty())temp=file;
    temp+=".tmp";
    {
        std::ofstream out(temp,std::ios::binary|std::ios::trunc);
        if (!out.write(bytes,length).flush()) throw std::runtime_error("无法写入任务状态");
    }
#ifdef _WIN32
    if (!MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
#else
    if (::rename(temp.c_str(),file.c_str())!=0)
#endif
        throw std::runtime_error("无法更新任务状态");
}
static json fileList(const lt::torrent_info &ti) {
    auto &layout=ti.layout();
    if (layout.num_files()>50000) throw std::runtime_error("种子文件数量过多");
    json out=json::array();
    for (auto i:layout.file_range()) {
        if (layout.pad_file_at(i)) continue;
        auto name=layout.file_path(i);
        auto path=utf8Path(name);
        if (path.has_root_path() || name.find(':')!=std::string::npos ||
            (layout.file_flags(i)&lt::file_storage::flag_symlink))
            throw std::runtime_error("不允许链接或绝对路径");
        for (const auto &part:path) {
            auto s=part.wstring();
            std::transform(s.begin(),s.end(),s.begin(),[](auto ch){return std::towlower(ch);});
            if (s.empty() || s==L".." || s==L"." || s.starts_with(L".cinesync-") || s.ends_with(L".") || s.ends_with(L" "))
                throw std::runtime_error("种子包含不安全路径");
        }
        std::replace(name.begin(),name.end(),'\\','/');
        out.push_back({int(i),name,layout.file_size(i)});
    }
    if (out.empty()) throw std::runtime_error("没有可下载的文件");
    return out;
}

static std::vector<lt::download_priority_t> priorities(const lt::torrent_info &ti,const std::set<int> &selected) {
    auto &layout=ti.layout();
    std::vector<lt::download_priority_t> out(layout.num_files(),lt::dont_download);
    bool any=false;
    for (auto i:layout.file_range()) {
        if (selected.contains(int(i)) && !layout.pad_file_at(i)) { out[int(i)]=lt::default_priority; any=true; }
    }
    if (!any) throw std::runtime_error("请至少选择一个文件");
    return out;
}
static lt::settings_pack limits(const json &job,bool offline=false) {
    lt::settings_pack settings;
    using S=lt::settings_pack;
    settings.set_int(S::connections_limit,transfer_policy::connections(job.value("connections",transfer_policy::defaultConnections)));
    settings.set_int(S::max_queued_disk_bytes,transfer_policy::cache(job.value("cacheMiB",transfer_policy::defaultCacheMiB))*1024*1024);
    settings.set_bool(S::enable_upnp,!offline&&job.value("upnp",false));
    settings.set_bool(S::enable_natpmp,!offline&&job.value("natpmp",false));
    settings.set_int(lt::settings_pack::download_rate_limit,std::max(0,job.value("down",0)));
    settings.set_int(lt::settings_pack::upload_rate_limit,std::max(0,job.value("up",0)));
    return settings;
}
static lt::session_params initialPolicy(const json &job,bool offline){
    using S=lt::settings_pack;
    auto cfg=limits(job,offline);
    const int threads=transfer_policy::disk(job.value("diskThreads",transfer_policy::defaultDiskThreads));
    cfg.set_int(S::aio_threads,threads);
    cfg.set_int(S::hashing_threads,1);
    if(threads>1)cfg.set_int(S::file_pool_size,40);
    lt::session_params setup(cfg);
    setup.disk_io_constructor=threads==1?lt::posix_disk_io_constructor:lt::pread_disk_io_constructor;
    return setup;
}
static void reportPolicy(const lt::settings_pack &cfg){
    using S=lt::settings_pack;
    report({{"policy",true},{"connections",cfg.get_int(S::connections_limit)},{"diskThreads",cfg.get_int(S::aio_threads)},
            {"cacheMiB",cfg.get_int(S::max_queued_disk_bytes)/(1024*1024)},
            {"upnp",cfg.get_bool(S::enable_upnp)},{"natpmp",cfg.get_bool(S::enable_natpmp)},
            {"down",cfg.get_int(S::download_rate_limit)},{"up",cfg.get_int(S::upload_rate_limit)}});
}
// Keep the primary source authoritative, including a private torrent's own
// tracker. Neither a saved tracker list nor a magnet may override it.
static void mergeTrackers(lt::add_torrent_params &base,const lt::add_torrent_params &extra){
    if((base.ti&&base.ti->priv())||(extra.ti&&extra.ti->priv()))return;
    const auto &lhs=base.info_hashes,&rhs=extra.info_hashes;
    if(!(lhs.has_v1()&&rhs.has_v1()&&lhs.v1==rhs.v1)&&!(lhs.has_v2()&&rhs.has_v2()&&lhs.v2==rhs.v2))return;
    if((lhs.has_v1()&&rhs.has_v1()&&lhs.v1!=rhs.v1)||(lhs.has_v2()&&rhs.has_v2()&&lhs.v2!=rhs.v2))return;
    std::set<std::string> seen;
    for(auto &item:base.trackers)seen.insert(transfer_policy::publicTracker(item));
    for(const auto &item:extra.trackers){
        if(base.trackers.size()>=32)break;
        const auto url=transfer_policy::publicTracker(item);
        if(url.empty()||!seen.insert(url).second)continue;
        base.trackers.push_back(url);
        base.tracker_tiers.resize(base.trackers.size(),0);
    }
}

struct Activity {
    struct Sample {Clock::time_point when;std::int64_t down,up;};
    std::deque<Sample> history;
    void sample(Clock::time_point now,const lt::torrent_status &st,json &message,bool held){
        if(held){history.clear();return;}
        history.push_back({now,st.total_payload_download,st.total_payload_upload});
        while(history.size()>1&&history[1].when<=now-12s)history.pop_front();
        const auto &first=history.front();
        const auto span=now-first.when;
        if(span<12s)return;
        const double seconds=std::chrono::duration<double>(span).count();
        message["windowDown"]=std::max(0.,(history.back().down-first.down)/seconds);
        message["windowUp"]=std::max(0.,(history.back().up-first.up)/seconds);
    }
};
static bool run(json job) {
    const auto config=utf8Path(job.at("config").get<std::string>());
    const auto path=job.at("path").get<std::string>();
    const auto dest=utf8Path(path);
    const auto resume=config/"resume.bin";
    const bool checkOnly=job.value("checkOnly",false);
    const bool readonlyRetry=checkOnly&&job.value("verify",false)&&job.value("pendingRecheck",false);
    if (!dest.is_absolute() || !fs::is_directory(dest) || (!readonlyRetry&&!fs::exists(dest/".cinesync-incomplete")))
        throw std::runtime_error("下载目录不可用");
    lt::add_torrent_params params;
    if (fs::exists(config/"meta.torrent")) {
        auto raw=read(config/"meta.torrent");
        params=lt::load_torrent_buffer(lt::span<const char>(raw.data(),raw.size()));
        if(params.ti&&!params.ti->priv()&&fs::exists(config/"magnet.txt")){
            lt::error_code ec;
            const auto extra=lt::parse_magnet_uri(read(config/"magnet.txt"),ec);
            if(!ec)mergeTrackers(params,extra);
        }
    } else params=lt::parse_magnet_uri(read(config/"magnet.txt"));
    if (!job.value("verify",false) && fs::exists(resume)) {
        auto raw=read(resume);
        lt::error_code ec;
        auto old=lt::read_resume_data(lt::span<const char>(raw.data(),raw.size()),ec);
        // A previous metadata-only attempt may have no info dictionary yet.
        // Never replace a newly supplied .torrent or its trackers with that state.
        if (!ec && old.info_hashes==params.info_hashes && (!params.ti||old.ti)) {
            if(params.ti)old.ti=params.ti;
            mergeTrackers(params,old);
            old.trackers=std::move(params.trackers);
            old.tracker_tiers=std::move(params.tracker_tiers);
            params=std::move(old);
        }
    }
    params.save_path=path;
    params.renamed_files.clear();
    params.flags &= ~(lt::torrent_flags::auto_managed | lt::torrent_flags::paused | lt::torrent_flags::seed_mode);
    auto inventory=[&](const lt::torrent_info &ti){
        auto list=fileList(ti);
        auto encoded=list.dump();
        store(config/"payload.json",encoded.data(),encoded.size());
        return list;
    };
    if (params.ti) inventory(*params.ti);
    std::set<int> selected=job.value("selected",std::set<int>());
    bool waiting=!params.ti || selected.empty(),asked=false;
    const bool offline=job.value("offline",false);
    const bool publicDht=!offline && !(params.ti&&params.ti->priv()) && !(params.flags & lt::torrent_flags::disable_dht);
    const auto routingPath=config.parent_path()/"dht-nodes-v1.json";
    const int trackers=int(params.trackers.size());
    if (checkOnly&&waiting){report({{"spaceBlocked",true}});return false;}
    if (waiting) params.flags|=lt::torrent_flags::upload_mode;
    else {
        params.flags&=~lt::torrent_flags::upload_mode;
        params.file_priorities=priorities(*params.ti,selected);
        // auto_managed is off, so upload_mode persists through the check.
        if(checkOnly)params.flags|=lt::torrent_flags::upload_mode;
    }
    auto setup=initialPolicy(job,offline);
    auto &settings=setup.settings;
    using S=lt::settings_pack;
    settings.set_bool(S::enable_lsd,false);

    // In upload_mode a newly discovered seed looks like an upload-to-upload
    // connection. Keep it while the user chooses files, then restore the policy.
    if(waiting)settings.set_bool(S::close_redundant_connections,false);
    settings.set_str(S::listen_interfaces,offline?"127.0.0.1:0":"0.0.0.0:0,[::]:0");
    settings.set_bool(S::enable_dht,publicDht);
    settings.set_str(S::dht_bootstrap_nodes,publicDht?
        "dht.libtorrent.org:25401,dht.transmissionbt.com:6881,router.bittorrent.com:6881":"");
    settings.set_int(S::alert_mask,int(std::uint32_t(lt::alert_category::error|lt::alert_category::tracker|lt::alert_category::dht|lt::alert_category::port_mapping)));
    if(publicDht) {
        std::error_code ec;
        if(fs::file_size(routingPath,ec)<=8192&&!ec){
            try {setup.dht_state=routing::decode(read(routingPath));}
            catch(const std::exception &){} // Optional cache may be replaced by a sibling.
        }
    }
    lt::session session(std::move(setup));
    if(offline&&job.value("limit_loopback",false)){
        // Loopback is normally exempt from speed limits. The fixture can opt
        // into real throttling without modifying any online connection policy.
        auto filter=session.get_peer_class_filter();
        auto local=lt::make_address("127.0.0.1");
        filter.add_rule(local,local,1u<<static_cast<std::uint32_t>(lt::session::global_peer_class_id));
        session.set_peer_class_filter(filter);
    }
    if(offline&&job.value("report_policy",false))reportPolicy(session.get_settings());
    bool held=job.value("hold",false);
    if(held)session.pause();
    auto handle=session.add_torrent(std::move(params));
    if (job.value("offline",false) && job.contains("loopback_port"))
        handle.connect_peer({lt::make_address("127.0.0.1"),job.at("loopback_port").get<unsigned short>()});
    auto update=Clock::now(),checkpoint=update+30s,last=update;
    auto metadataWait=Clock::duration::zero(),idle=metadataWait;
    checkpoint-=std::chrono::seconds(std::hash<std::string>{}(path)%12);
    metadataWait=std::chrono::seconds(job.value("resumeWait",0));
    Discovery discovery;
    discovery.attempts=job.value("resumeRetries",0);
    if(discovery.attempts)discovery.next=std::chrono::duration_cast<std::chrono::seconds>(metadataWait)+45s;
    int routes=0,trackerReplies=0,trackerErrors=0,metadataErrors=0;
    int mapping=0;
    auto statsDue=update,cacheDue=update+15s;
    const int routeCounter=lt::find_metric_idx("dht.dht_nodes");
    auto saveRoutes=[&]{
        if(!publicDht||routes<5)return;
        try {
            auto cached=routing::encode(session.session_state(lt::session_handle::save_dht_state).dht_state);
            if(cached.at("nodes").size()<5)return;
            auto data=cached.dump();
            // Each worker stages its own file, then atomically replaces the shared cache.
            store(routingPath,data.data(),data.size(),config/"dht-nodes-v1.json");
        }catch(const std::exception &){} // Missing/locked cache cannot fail a download.
    };
    std::int64_t previous=-1,payload=-1;
    auto deadline=[](const json &settings){
        return std::chrono::seconds(60*std::clamp(settings.value("metadataMinutes",30),0,1440));
    };
    auto timeout=offline?std::chrono::seconds(std::clamp(job.value("testTimeout",120),1,120)):deadline(job);
    bool pendingSave=false,lastSaveOK=false,retrySave=false;
    auto requested=update,dirtySince=update;
    Activity activity;
    auto acknowledge=[&](bool success){
        pendingSave=false;
        lastSaveOK=success;
        if(!success&&!retrySave)dirtySince=requested;
        retrySave=!success;
        if(!success)checkpoint=Clock::now()+4s;
    };
    auto drain=[&]{
        std::vector<lt::alert*> alerts;
        session.pop_alerts(&alerts);
        for (auto a:alerts) {
            if(auto m=lt::alert_cast<lt::portmap_alert>(a);m&&m->external_port>0)mapping=1;
            if(lt::alert_cast<lt::portmap_error_alert>(a)&&mapping==0)mapping=-1;
            if(auto stats=lt::alert_cast<lt::session_stats_alert>(a)){
                auto counts=stats->counters();
                if(routeCounter>=0&&routeCounter<counts.size())routes=int(counts[routeCounter]);
            }
            if(lt::alert_cast<lt::tracker_reply_alert>(a))++trackerReplies;
            if(lt::alert_cast<lt::tracker_error_alert>(a))++trackerErrors;
            if(lt::alert_cast<lt::metadata_failed_alert>(a))++metadataErrors;
            if (lt::alert_cast<lt::save_resume_data_failed_alert>(a)) {
                acknowledge(false);
            }
            if (auto data=lt::alert_cast<lt::save_resume_data_alert>(a)) {
                try{
                    auto buf=lt::write_resume_data_buf(data->params);
                    if(buf.empty()||buf.size()>32*1024*1024)throw std::runtime_error("断点大小异常");
                    store(resume,buf.data(),buf.size());
                    acknowledge(true);
                }catch(const std::exception &){acknowledge(false);}
            }
        }
    };
    auto save=[&]{
        handle.save_resume_data(lt::torrent_handle::save_info_dict | lt::torrent_handle::flush_disk_cache);
        pendingSave=true;
        requested=Clock::now();
    };
    bool finished=false;
    bool announcePort=offline&&job.value("report_port",false);
    while (true) {
        drain();
        auto now=Clock::now();
        // Dirty state is inspected at least every 30 s. Do not run another
        // 30 s without a durable checkpoint, or pile up duplicate requests.
        if((retrySave&&now-dirtySince>=30s)||(pendingSave&&now-requested>=30s))
            throw std::runtime_error("断点连续写入失败或超时，已停止下载，请检查磁盘空间后重试");
        if(now>=checkpoint&&!pendingSave){
            if(retrySave||handle.need_save_resume_data())save();
            checkpoint=now+30s;
        }
        if (now>=update) {
            update=now+500ms;
            if(announcePort&&session.listen_port()){
                report({{"port",session.listen_port()}});announcePort=false;
            }
            auto st=handle.status();
            if (st.errc) throw std::runtime_error(st.errc.message());
            const auto delta=now-last;last=now;
            if(publicDht&&!held&&now>=statsDue){
                session.post_session_stats();
                statsDue=now+(!st.has_metadata?1s:10s);
            }
            if(now>=cacheDue){saveRoutes();cacheDue=now+300s;}
            auto lookup=[&](Clock::duration age){
                if(offline)return;
                auto action=discovery.poll(std::chrono::duration_cast<std::chrono::seconds>(age),routes,st.num_peers);
                if(action!=Discovery::None&&publicDht)handle.force_dht_announce();
                if(action==Discovery::All)handle.force_reannounce();
            };
            if(!held&&!st.has_metadata){
                metadataWait+=delta;
                if(timeout>0s&&metadataWait>=timeout)
                    throw std::runtime_error("获取元数据超时，未找到可用来源。请重试或补充相同资源的种子文件");
                lookup(metadataWait);
            }
            if (waiting && st.has_metadata && !asked) {
                report({{"files",inventory(*handle.torrent_file())}});
                asked=true;
            }
            bool done=!waiting && st.is_finished && st.total_wanted>0 && st.total_wanted_done>=st.total_wanted;
            const bool checking=st.state==lt::torrent_status::checking_files || st.state==lt::torrent_status::checking_resume_data;
            if(checkOnly&&!held&&!checking&&!done&&st.state==lt::torrent_status::downloading){
                report({{"spaceBlocked",true}});break;
            }
            if(!held&&(!st.has_metadata||(!waiting&&!checking&&!done))&&previous==st.total_wanted_done&&
               payload==st.total_payload_download)idle+=delta;
            else {
                idle=Clock::duration::zero();
                if(st.has_metadata)discovery={};
            }
            if(st.has_metadata&&idle>=5s)lookup(idle);
            payload=st.total_payload_download;
            previous=st.total_wanted_done;
            auto state=held?"联机暂停":!st.has_metadata?"获取元数据":waiting?"等待选择":checking?"校验中":done?"做种中":idle>=60s?"等待可用分块":"下载中";
            json message={{"name",st.name},{"state",state},{"size",st.total_wanted},{"received",st.total_wanted_done},
                    {"speed",st.download_rate},{"upload",st.upload_rate},{"peers",st.num_peers},{"seeds",st.num_seeds},{"trackers",trackers},
                    {"idleSeconds",std::chrono::duration_cast<std::chrono::seconds>(idle).count()},
                    {"routes",routes},{"candidates",st.list_peers},{"trackerReplies",trackerReplies},{"mapping",mapping},
                    {"trackerErrors",trackerErrors},{"metadataErrors",metadataErrors},
                    {"metadataWait",std::chrono::duration_cast<std::chrono::seconds>(metadataWait).count()},{"retries",discovery.attempts}};
            activity.sample(now,st,message,held);
            report(message);
            if (done && !checking && !finished && !held) {
                json skip=json::array();
                auto list=fileList(*handle.torrent_file());
                for (auto &item:list) if (!selected.contains(item.at(0).get<int>())) skip.push_back(item.at(1));
                auto data=skip.dump();
                store(dest/".cinesync-skip",data.data(),data.size());
                finished=true;
                if (!job.value("seed",false)) break;
                report({{"verified",true}});
            }
        }
        if (auto cmd=input()) {
            if (cmd->value("stop",false)) break;
            if (!offline && cmd->value("announce",false)) {
                handle.force_reannounce();
                if(publicDht)handle.force_dht_announce();
                metadataWait=idle=Clock::duration::zero();discovery={};update=now;
            }
            if(!offline&&cmd->contains("metadataMinutes"))timeout=deadline(*cmd);
            if(cmd->contains("down")){
                // Never let a settings message change the process isolation flag or disk backend.
                for(const char *k:{"down","up","connections","cacheMiB","upnp","natpmp"}){
                    if(!cmd->contains(k))continue;
                    if((std::string_view(k)=="upnp"||std::string_view(k)=="natpmp")&&job.value(k,false)!=cmd->at(k).get<bool>())mapping=0;
                    job[k]=cmd->at(k);
                }
                session.apply_settings(limits(job,offline));
                if(offline&&job.value("report_policy",false))reportPolicy(session.get_settings());
            }
            if (cmd->contains("hold") && held!=cmd->value("hold",false)) {
                held=cmd->value("hold",false);
                if(held){session.pause();checkpoint=now;}else session.resume();
                update=now;
            }
            if (cmd->contains("selected") && waiting && asked) {
                selected=cmd->at("selected").get<std::set<int>>();
                handle.prioritize_files(priorities(*handle.torrent_file(),selected));
                handle.unset_flags(lt::torrent_flags::upload_mode);
                lt::settings_pack normal;
                normal.set_bool(S::close_redundant_connections,true);
                session.apply_settings(normal);
                waiting=false;
                update=now+500ms;
            }
        } else std::this_thread::sleep_for(90ms);
    }
    saveRoutes();
    handle.pause();
    // An outstanding periodic snapshot cannot acknowledge the final flush.
    auto end=Clock::now()+3s;
    auto waitForSave=[&]{
        while(pendingSave){
            if(Clock::now()>=end)throw std::runtime_error("断点写入超时");
            session.wait_for_alert(80ms);
            drain();
        }
    };
    waitForSave();
    for(int attempt=0;attempt<3;++attempt){
        save();
        waitForSave();
        if(lastSaveOK)break;
        if(Clock::now()>=end)break;
        std::this_thread::sleep_for(120ms);
    }
    if(!lastSaveOK)throw std::runtime_error("未能写入断点");
    // A worker owns one torrent. The session destructor joins the disk and
    // network threads. Publish the final state only after that barrier.
    return finished;
}
int main(int argc,char **argv) {
    if(argc==2 && std::string(argv[1])=="--inspect-policy"){
        auto cfg=limits(json::object());
        std::cout<<cfg.get_int(lt::settings_pack::connections_limit)<<std::endl;
        return 0;
    }
    try {
        if(argc==2&&std::string_view(argv[1])=="--inspect-settings"){
            // Configuration only, never opens a session.
            json request;std::cin>>request;
            reportPolicy(initialPolicy(request,request.value("offline",false)).settings);
            return 0;
        }
        for (;;) {
            if (auto job=input()) {
                if(job->contains("inspect")){
                    auto cfg=utf8Path(job->at("inspect").get<std::string>());
                    lt::add_torrent_params p;
                    if(fs::exists(cfg/"meta.torrent")){
                        auto data=read(cfg/"meta.torrent");
                        p=lt::load_torrent_buffer(lt::span<char const>(data.data(),data.size()));
                    }else if(fs::exists(cfg/"resume.bin")){
                        auto data=read(cfg/"resume.bin");
                        p=lt::read_resume_data(lt::span<char const>(data.data(),data.size()));
                        if(p.info_hashes!=lt::parse_magnet_uri(read(cfg/"magnet.txt")).info_hashes)return 3;
                    }
                    report(p.ti?fileList(*p.ti):json::array());
                    return 0;
                }
                if(job->contains("share")){
                    auto data=read(utf8Path(job->at("share").get<std::string>()));
                    if(data.size()>1024000)return 3;
                    auto params=lt::load_torrent_buffer(lt::span<char const>(data.data(),data.size()));
                    if(!params.ti||params.ti->priv())return 4;
                    auto info=params.ti->info_section();
                    std::string clean="d4:info";
                    clean.append(info.data(),info.size());clean.push_back('e');
#ifdef _WIN32
                    DWORD count=0;
                    return WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),clean.data(),DWORD(clean.size()),&count,nullptr)&&count==clean.size()?0:5;
#else
                    std::cout.write(clean.data(),clean.size()).flush();
                    return std::cout.good()?0:5;
#endif
                }
                if (!job->value("stop",false)) {
                    const bool finished=run(*job);
                    report({{"stopped",true},{"complete",finished}});
                }
                return 0;
            }
            std::this_thread::sleep_for(10ms);
        }
    } catch (const std::exception &e) {
        report({{"error",std::string(e.what()).substr(0,300)}});
        return 1;
    }
}
