// The built Kerosene.asi loads on every ViceHook it ever shipped with (0.15.0). run-tests.cmd builds and runs this:
//   old_vicehook_test <Kerosene.asi> <this folder> <an empty folder to work in>
// For each version in exports.txt it builds a stand-in ViceHook.dll with exactly those exports (stand_in.c), then loads
// Kerosene.asi beside it in a process of its own, as ViceHook does: Windows refuses it when one call it imports is
// missing. DllMain only registers Kerosene's scripts; they are counted and never run (they need the game).
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {
constexpr int kCountOrdinal = 9999;             // stand_in.c's vhCount
constexpr const char* kTakenOut = "scriptWait";  // the case that must fail: Kerosene can't do without this one

struct Version { std::string name; std::vector<std::string> exports; };

std::vector<Version> readVersions(const fs::path& file) {
    std::vector<Version> out;
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[') {
            Version v{line.substr(1, line.find(']') - 1), {}};
            if (!out.empty()) v.exports = out.back().exports;
            out.push_back(v);
        } else if (!out.empty()) {
            std::istringstream words(line);
            for (std::string w; words >> w;) out.back().exports.push_back(w);
        }
    }
    return out;
}

bool buildStandIn(const Version& v, const fs::path& source, const fs::path& dir) {
    int major = 0, minor = 0, patch = 0;
    if (std::sscanf(v.name.c_str(), "%d.%d.%d", &major, &minor, &patch) != 3) return false;
    std::ofstream def(dir / "ViceHook.def");
    def << "LIBRARY ViceHook.dll\nEXPORTS\n";
    for (const std::string& e : v.exports) {
        const char* does = e == "getHookVersion" ? "vhVersion" : e == "scriptRegister" ? "vhScriptRegister"
                         : e == "keyboardHandlerRegister" ? "vhKeyboardRegister"
                         : e == "scriptUnregister" || e == "keyboardHandlerUnregister" ? "vhUnregister" : "vhNothing";
        def << "    " << e << '=' << does << '\n';
    }
    def << "    vhCount @" << kCountOrdinal << " NONAME\n";
    def.close();
    char version[16];
    std::snprintf(version, sizeof version, "0x%06X", major << 16 | minor << 8 | patch);
    const std::wstring d = dir.wstring() + L"\\";
    const std::wstring cmd = L"\"cl /nologo /LD /MT /W3 /DSTAND_IN_VERSION=" + std::wstring(version, version + std::strlen(version)) +
        L" \"" + source.wstring() + L"\" /Fo\"" + d + L"stand_in.obj\" /Fe\"" + d + L"ViceHook.dll\" /link /DEF:\"" + d +
        L"ViceHook.def\" /IMPLIB:\"" + d + L"ViceHook.lib\" > \"" + d + L"build.log\" 2>&1\"";
    return _wsystem(cmd.c_str()) == 0;
}

// The child: loads Kerosene.asi on the ViceHook.dll of `dir`, and unloads it. 0 when all of it went well.
int load(const fs::path& dir) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);  // no window when it can't load
    const HMODULE hook = LoadLibraryW((dir / "ViceHook.dll").c_str());
    if (!hook) { std::printf("the stand-in ViceHook.dll didn't load (Windows error %lu)", GetLastError()); return 1; }
    const auto count = reinterpret_cast<int (*)(int)>(GetProcAddress(hook, MAKEINTRESOURCEA(kCountOrdinal)));
    const auto version = reinterpret_cast<unsigned (*)()>(GetProcAddress(hook, "getHookVersion"));
    if (!count || !version) { std::printf("the stand-in ViceHook.dll is wrong"); return 1; }
    const HMODULE kerosene = LoadLibraryW((dir / "Kerosene.asi").c_str());
    if (!kerosene) {
        const DWORD error = GetLastError();
        std::printf("Kerosene.asi did not load, Windows error %lu%s", error,
                    error == ERROR_PROC_NOT_FOUND ? " (a call it imports isn't in this ViceHook.dll)" : "");
        return error == ERROR_PROC_NOT_FOUND ? 2 : 1;
    }
    const int scripts = count(0), keyboards = count(1);
    FreeLibrary(kerosene);
    const bool gone = !GetModuleHandleW(L"Kerosene.asi");
    std::printf("getHookVersion 0x%06X, %d scripts and %d keyboard handler registered, %s", version(), scripts, keyboards,
                gone && count(2) >= 2 ? "unloaded again" : "NOT unloaded cleanly");
    return scripts > 0 && keyboards > 0 && gone && count(2) >= 2 ? 0 : 1;
}

// Runs load() in a process of its own, that knows no other folder than `dir`. Its exit code, or -1.
int runChild(const fs::path& dir, std::string* said) {
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const fs::path outPath = dir.parent_path() / (dir.filename().wstring() + L".txt");
    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    const HANDLE out = CreateFileW(outPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, 0, nullptr);
    if (out == INVALID_HANDLE_VALUE) return -1;
    STARTUPINFOW si{sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = out;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + std::wstring(self) + L"\" --load \"" + dir.wstring() + L"\"";
    DWORD code = DWORD(-1);
    const bool started = CreateProcessW(self, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi) != 0;
    bool stuck = false;
    if (started) {
        stuck = WaitForSingleObject(pi.hProcess, 20000) != WAIT_OBJECT_0;
        if (stuck) TerminateProcess(pi.hProcess, DWORD(-1));
        WaitForSingleObject(pi.hProcess, 5000);
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    CloseHandle(out);
    std::ifstream in(outPath);
    std::getline(in, *said);
    if (stuck) *said += " STUCK: stopped after 20 s";
    else if (code > 2) { char b[48]; std::snprintf(b, sizeof b, " the process ended with 0x%08lX", code); *said += b; }
    return int(code);
}

// One version: true when Kerosene.asi loaded there, or for `mustFail`, when Windows refused it over the missing call.
bool test(const Version& v, bool mustFail, const fs::path& asi, const fs::path& here, const fs::path& work) {
    const fs::path name = v.name + (mustFail ? "-broken" : ""), build = work / "build" / name, dir = work / name;
    std::string said;
    bool ok = false;
    fs::create_directories(build);
    fs::create_directories(dir);
    if (!buildStandIn(v, here / "stand_in.c", build)) {
        said = "the stand-in ViceHook.dll didn't build: " + (build / "build.log").string();
    } else {
        fs::copy_file(build / "ViceHook.dll", dir / "ViceHook.dll");
        fs::copy_file(asi, dir / "Kerosene.asi");
        ok = runChild(dir, &said) == (mustFail ? 2 : 0);
        int files = 0;
        for (const auto& e : fs::recursive_directory_iterator(dir)) { (void)e; ++files; }
        if (files != 2) { ok = false; said += ", and it WROTE FILES in its folder"; }
    }
    std::printf("%s  ViceHook %s%s (%zu calls): %s\n", ok ? "PASS" : "FAIL", v.name.c_str(),
                mustFail ? (std::string(" without ") + kTakenOut + ", must not load").c_str() : "", v.exports.size(), said.c_str());
    std::fflush(stdout);
    return ok;
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
    static_assert(sizeof(void*) == 8, "build it for x64, as Kerosene.asi is");
    if (argc == 3 && !wcscmp(argv[1], L"--load")) return load(argv[2]);
    if (argc != 4) { std::printf("run-tests.cmd runs this\n"); return 1; }
    const fs::path asi = argv[1], here = argv[2], work = argv[3];
    // Kerosene writes nothing when it's only loaded. If that ever changes, it doesn't reach the user's own folders.
    const fs::path home = work / "home";
    fs::create_directories(home);
    for (const wchar_t* name : {L"USERPROFILE", L"APPDATA", L"LOCALAPPDATA"}) SetEnvironmentVariableW(name, home.c_str());
    const std::vector<Version> versions = readVersions(here / "exports.txt");
    if (versions.empty()) { std::printf("FAIL  no versions in %s\n", (here / "exports.txt").string().c_str()); return 1; }
    int passed = 0, failed = 0;
    auto run = [&](const Version& v, bool mustFail) { ++(test(v, mustFail, asi, here, work) ? passed : failed); };
    for (const Version& v : versions) run(v, false);
    // The same newest ViceHook without one call: when this loads too, the lines above prove nothing.
    Version broken = versions.back();
    for (size_t i = broken.exports.size(); i-- > 0;)
        if (broken.exports[i] == kTakenOut) broken.exports.erase(broken.exports.begin() + i);
    run(broken, true);
    std::printf("%d passed, %d failed\n", passed, failed);
    if (failed) std::printf("A call it imports that isn't there: python tools\\check_vicehook_calls.py <Kerosene.asi> names it.\n");
    return failed ? 1 : 0;
}
