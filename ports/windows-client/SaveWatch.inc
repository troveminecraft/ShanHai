namespace client::creation { std::wstring quote(std::wstring const &); }
namespace client::savewatch {
inline std::filesystem::path ticket;
inline HANDLE worker = nullptr;
inline std::filesystem::path queue;
inline unsigned serial = 0;
// The helper waits on this exact process handle via OpenProcess. It never
// opens the live database, even when the server is already torn down.
inline void track(std::filesystem::path const &root) {
    namespace fs=std::filesystem;
    using creation::quote;
    auto mod=fs::absolute(terrain::clientMod().getModDir()).lexically_normal();
    auto exe=mod/"runtime/python/python.exe";
    auto script=mod/"save-tools/save_world.py";
    if (!fs::is_regular_file(script) || !fs::is_regular_file(exe)) {
        terrain::log().warn("Save audit tools unavailable");
        return;
    }
    if (queue.empty()) {
        queue=mod.parent_path().parent_path()/"mountains-seas-saves"/"sessions"/
              (std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
        fs::create_directories(queue);
    }
    auto file=queue/(std::to_string(++serial)+".active");
    std::ofstream stream(file,std::ios::binary);
    auto path=fs::absolute(root).lexically_normal().generic_u8string();
    stream.write(reinterpret_cast<char const*>(path.data()),path.size());
    stream.close();
    if (!stream) throw std::runtime_error("Cannot record save audit ticket");
    ticket=file;
    if (worker && WaitForSingleObject(worker,0)==WAIT_TIMEOUT) return;
    if (worker) { CloseHandle(worker); worker=nullptr; }
    auto cmd=quote(exe.wstring())+L" -I -B -X utf8 "+quote(script.wstring())+L" watch "+
             quote(queue.wstring())+L" "+std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW si{};
    si.cb=sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,
                        CREATE_NO_WINDOW|BELOW_NORMAL_PRIORITY_CLASS,nullptr,mod.c_str(),&si,&pi))
        throw std::runtime_error("Cannot launch save audit");
    CloseHandle(pi.hThread);
    worker=pi.hProcess;
    terrain::log().info("Save audit: queued for game exit");
}
}
