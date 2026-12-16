/* One task per child. UTF-8 JSON on inherited pipes, no shell or listening RPC port. */
#include <libtorrent/session.hpp>
#include <libtorrent/posix_disk_io.hpp>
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
static void store(const fs::path &file,const char *bytes,std::size_t length) {
    auto temp=file;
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
static lt::settings_pack limits(const json &job) {
    lt::settings_pack settings;
    settings.set_int(lt::settings_pack::download_rate_limit,std::max(0,job.value("down",0)));
    settings.set_int(lt::settings_pack::upload_rate_limit,std::max(0,job.value("up",0)));
    return settings;
}
static bool run(json job) {
    const auto config=utf8Path(job.at("config").get<std::string>());
    const auto path=job.at("path").get<std::string>();
    const auto dest=utf8Path(path);
    const auto resume=config/"resume.bin";
    if (!dest.is_absolute() || !fs::is_directory(dest) || !fs::exists(dest/".cinesync-incomplete"))
        throw std::runtime_error("下载目录不可用");
    lt::add_torrent_params params;
    if (fs::exists(config/"meta.torrent")) {
        auto raw=read(config/"meta.torrent");
        params=lt::load_torrent_buffer(lt::span<const char>(raw.data(),raw.size()));
    } else params=lt::parse_magnet_uri(read(config/"magnet.txt"));
    if (!job.value("verify",false) && fs::exists(resume)) {
        auto raw=read(resume);
        lt::error_code ec;
        auto old=lt::read_resume_data(lt::span<const char>(raw.data(),raw.size()),ec);
        if (!ec && old.info_hashes==params.info_hashes) params=std::move(old);
    }
    params.save_path=path;
    params.renamed_files.clear();
    params.flags &= ~(lt::torrent_flags::auto_managed | lt::torrent_flags::paused | lt::torrent_flags::seed_mode);
    if (params.ti) fileList(*params.ti);
    std::set<int> selected=job.value("selected",std::set<int>());
    bool waiting=!params.ti || selected.empty(),asked=false;
    if (waiting) params.flags|=lt::torrent_flags::upload_mode;
    else {
        params.flags&=~lt::torrent_flags::upload_mode;
        params.file_priorities=priorities(*params.ti,selected);
    }
    auto settings=limits(job);
    using S=lt::settings_pack;
    settings.set_bool(S::enable_upnp,false);
    settings.set_bool(S::enable_natpmp,false);
    settings.set_bool(S::enable_lsd,false);
    settings.set_int(S::connections_limit,64);
    if (job.value("offline",false)) {
        settings.set_str(S::listen_interfaces,"127.0.0.1:0");
        settings.set_bool(S::enable_dht,false);
        settings.set_str(S::dht_bootstrap_nodes,"");
    } else settings.set_str(S::listen_interfaces,"0.0.0.0:0,[::]:0");
    // Isolate the Windows storage handles to one disk thread. In particular
    // no mapped views are needed while a verified file is handed to the library.
    lt::session_params setup(settings);
    setup.disk_io_constructor=lt::posix_disk_io_constructor;
    lt::session session(std::move(setup));
    bool held=job.value("hold",false);
    if(held)session.pause();
    auto handle=session.add_torrent(std::move(params));
    if (job.value("offline",false) && job.contains("loopback_port"))
        handle.connect_peer({lt::make_address("127.0.0.1"),job.at("loopback_port").get<unsigned short>()});
    auto update=Clock::now(),checkpoint=update+30s;
    auto drain=[&]{
        std::vector<lt::alert*> alerts;
        session.pop_alerts(&alerts);
        bool saved=false;
        for (auto a:alerts) {
            if (auto data=lt::alert_cast<lt::save_resume_data_alert>(a)) {
                auto buf=lt::write_resume_data_buf(data->params);
                store(resume,buf.data(),buf.size());
                saved=true;
            }
        }
        return saved;
    };
    auto save=[&]{
        handle.save_resume_data(lt::torrent_handle::save_info_dict | lt::torrent_handle::flush_disk_cache);
    };
    bool finished=false;
    while (true) {
        drain();
        auto now=Clock::now();
        if (now>=checkpoint) { save(); checkpoint=now+30s; }
        if (now>=update) {
            update=now+500ms;
            auto st=handle.status();
            if (st.errc) throw std::runtime_error(st.errc.message());
            if (waiting && st.has_metadata && !asked) {
                report({{"files",fileList(*handle.torrent_file())}});
                asked=true;
            }
            bool done=!waiting && st.is_finished && st.total_wanted>0 && st.total_wanted_done>=st.total_wanted;
            const bool checking=st.state==lt::torrent_status::checking_files || st.state==lt::torrent_status::checking_resume_data;
            auto state=held?"联机暂停":!st.has_metadata?"获取元数据":waiting?"等待选择":checking?"校验中":done?"做种中":"下载中";
            report({{"name",st.name},{"state",state},{"size",st.total_wanted},{"received",st.total_wanted_done},
                    {"speed",st.download_rate},{"upload",st.upload_rate},{"peers",st.num_peers}});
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
            if (cmd->contains("down")) session.apply_settings(limits(*cmd));
            if (cmd->contains("hold") && held!=cmd->value("hold",false)) {
                held=cmd->value("hold",false);
                if(held)session.pause();else session.resume();
                update=now;
            }
            if (cmd->contains("selected") && waiting && asked) {
                selected=cmd->at("selected").get<std::set<int>>();
                handle.prioritize_files(priorities(*handle.torrent_file(),selected));
                handle.unset_flags(lt::torrent_flags::upload_mode);
                waiting=false;
                update=now+500ms;
            }
        } else std::this_thread::sleep_for(90ms);
    }
    handle.pause();
    save();
    auto end=Clock::now()+3s;
    while (!drain() && Clock::now()<end) session.wait_for_alert(80ms);
    // A worker owns one torrent. The session destructor joins the disk and
    // network threads. Publish the final state only after that barrier.
    return finished;
}
int main() {
    try {
        for (;;) {
            if (auto job=input()) {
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
