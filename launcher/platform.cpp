#include "platform.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace gt4l::platform {

namespace {

fs::path P(const std::string &utf8) { return fs::path(reinterpret_cast<const char8_t *>(utf8.c_str())); }

std::string S(const fs::path &p) {
    const std::u8string u = p.u8string();
    return std::string(reinterpret_cast<const char *>(u.data()), u.size());
}

#ifdef _WIN32
std::wstring W(const std::string &utf8) {
    if (utf8.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), w.data(), n);
    return w;
}

std::string U(const std::wstring &w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

// CommandLineToArgvW-compatible quoting.
std::wstring quote(const std::wstring &arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) return arg;
    std::wstring out = L"\"";
    for (std::size_t i = 0;; ++i) {
        std::size_t slashes = 0;
        while (i < arg.size() && arg[i] == L'\\') ++i, ++slashes;
        if (i == arg.size()) {
            out.append(slashes * 2, L'\\');
            break;
        }
        if (arg[i] == L'"') {
            out.append(slashes * 2 + 1, L'\\');
            out += L'"';
        } else {
            out.append(slashes, L'\\');
            out += arg[i];
        }
    }
    out += L'"';
    return out;
}

void apply_env(const Env &env) {
    for (const auto &[k, v] : env) SetEnvironmentVariableW(W(k).c_str(), v.empty() ? nullptr : W(v).c_str());
}
#else
void apply_env(const Env &env) {
    for (const auto &[k, v] : env) {
        if (v.empty()) unsetenv(k.c_str());
        else setenv(k.c_str(), v.c_str(), 1);
    }
}
#endif

}  // namespace

std::string exe_path() {
#ifdef _WIN32
    std::wstring buf(32768, L'\0');
    const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    buf.resize(n);
    return U(buf);
#else
    std::error_code ec;
    return S(fs::read_symlink("/proc/self/exe", ec));
#endif
}

std::string exe_dir() { return parent_dir(exe_path()); }
std::string join(const std::string &a, const std::string &b) { return S(P(a) / P(b)); }
std::string file_name(const std::string &path) { return S(P(path).filename()); }
std::string parent_dir(const std::string &path) { return S(P(path).parent_path()); }

bool exists(const std::string &path) {
    std::error_code ec;
    return !path.empty() && fs::exists(P(path), ec);
}

bool is_dir(const std::string &path) {
    std::error_code ec;
    return fs::is_directory(P(path), ec);
}

std::int64_t file_size(const std::string &path) {
    std::error_code ec;
    const auto n = fs::file_size(P(path), ec);
    return ec ? -1 : static_cast<std::int64_t>(n);
}

bool make_dirs(const std::string &path) {
    std::error_code ec;
    fs::create_directories(P(path), ec);
    return is_dir(path);
}

bool rename_path(const std::string &from, const std::string &to) {
    std::error_code ec;
    fs::rename(P(from), P(to), ec);
    return !ec;
}

bool remove_path(const std::string &path) {
    std::error_code ec;
    fs::remove_all(P(path), ec);
    return !ec;
}

bool copy_file(const std::string &from, const std::string &to) {
    std::error_code ec;
    fs::copy_file(P(from), P(to), fs::copy_options::overwrite_existing, ec);
    return !ec;
}

bool writable_dir(const std::string &dir) {
    const std::string probe = join(dir, ".write-test");
    std::ofstream f(P(probe));
    if (!f) return false;
    f.close();
    remove_path(probe);
    return true;
}

std::vector<std::string> list_files(const std::string &dir) {
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(P(dir), ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec)) out.push_back(S(fs::relative(it->path(), P(dir), ec)));
    return out;
}

std::string read_text(const std::string &path) {
    std::ifstream f(P(path), std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

bool write_text(const std::string &path, const std::string &text) {
    const std::string tmp = path + ".tmp";
    {
        std::ofstream f(P(tmp), std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << text;
        if (!f) return false;
    }
    std::error_code ec;
    fs::rename(P(tmp), P(path), ec);  // atomic replace on both systems
    return !ec;
}

#ifdef _WIN32

bool Process::valid() const { return handle != nullptr; }

bool spawn(const std::vector<std::string> &argv, const Env &env, const std::string &log_path,
           const std::string &cwd, Process &out, std::string &error) {
    std::wstring cmd;
    for (const auto &a : argv) {
        if (!cmd.empty()) cmd += L' ';
        cmd += quote(W(a));
    }
    apply_env(env);
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE log = INVALID_HANDLE_VALUE;
    STARTUPINFOW si{};
    si.cb = sizeof si;
    if (!log_path.empty()) {
        log = CreateFileW(W(log_path).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS,
                          FILE_ATTRIBUTE_NORMAL, nullptr);
        if (log != INVALID_HANDLE_VALUE) {
            si.dwFlags |= STARTF_USESTDHANDLES;
            si.hStdOutput = log;
            si.hStdError = log;
            si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        }
    }
    PROCESS_INFORMATION pi{};
    const std::wstring wcwd = W(cwd);
    const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                   wcwd.empty() ? nullptr : wcwd.c_str(), &si, &pi);
    if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
    if (!ok) {
        error = "could not start " + argv[0] + " (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    CloseHandle(pi.hThread);
    out.handle = pi.hProcess;
    return true;
}

bool running(Process &p, int &exit_code) {
    if (!p.handle) return false;
    if (WaitForSingleObject(static_cast<HANDLE>(p.handle), 0) == WAIT_TIMEOUT) return true;
    DWORD code = 0;
    GetExitCodeProcess(static_cast<HANDLE>(p.handle), &code);
    exit_code = static_cast<int>(code);
    CloseHandle(static_cast<HANDLE>(p.handle));
    p.handle = nullptr;
    return false;
}

void terminate(Process &p) {
    if (p.handle) TerminateProcess(static_cast<HANDLE>(p.handle), 1);
}

int run_wait(const std::vector<std::string> &argv, const std::string &log_path) {
    Process p;
    std::string err;
    if (!spawn(argv, {}, log_path, {}, p, err)) return -1;
    WaitForSingleObject(static_cast<HANDLE>(p.handle), INFINITE);
    int code = -1;
    running(p, code);
    return code;
}

void open_url(const std::string &url) { ShellExecuteW(nullptr, L"open", W(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
void open_folder(const std::string &path) { ShellExecuteW(nullptr, L"explore", W(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL); }

std::string pick_file(const std::string &title, const std::string &filter_name, const std::vector<std::string> &patterns,
                      const std::string &start_dir) {
    std::wstring filter = W(filter_name);
    filter += L'\0';
    for (std::size_t i = 0; i < patterns.size(); ++i) {
        if (i) filter += L';';
        filter += W(patterns[i]);
    }
    filter += L'\0';
    filter += L"All files";
    filter += L'\0';
    filter += L"*.*";
    filter += L'\0';
    filter += L'\0';
    wchar_t file[32768] = L"";
    const std::wstring wtitle = W(title), wdir = W(start_dir);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof ofn;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = file;
    ofn.nMaxFile = 32768;
    ofn.lpstrTitle = wtitle.c_str();
    ofn.lpstrInitialDir = wdir.empty() ? nullptr : wdir.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    return GetOpenFileNameW(&ofn) ? U(file) : std::string();
}

#else

bool Process::valid() const { return pid > 0; }

bool spawn(const std::vector<std::string> &argv, const Env &env, const std::string &log_path,
           const std::string &cwd, Process &out, std::string &error) {
    std::vector<char *> args;
    for (const auto &a : argv) args.push_back(const_cast<char *>(a.c_str()));
    args.push_back(nullptr);
    const pid_t pid = fork();
    if (pid < 0) {
        error = "fork failed";
        return false;
    }
    if (pid == 0) {
        apply_env(env);
        if (!log_path.empty()) {
            const int fd = ::open(log_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd >= 0) {
                dup2(fd, 1);
                dup2(fd, 2);
                ::close(fd);
            }
        }
        if (!cwd.empty() && chdir(cwd.c_str()) != 0) _exit(126);
        execvp(args[0], args.data());
        _exit(127);
    }
    out.pid = pid;
    return true;
}

bool running(Process &p, int &exit_code) {
    if (p.pid <= 0) return false;
    int status = 0;
    const pid_t r = waitpid(p.pid, &status, WNOHANG);
    if (r == 0) return true;
    exit_code = r < 0 ? -1 : WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    p.pid = -1;
    return false;
}

void terminate(Process &p) {
    if (p.pid > 0) kill(p.pid, SIGTERM);
}

int run_wait(const std::vector<std::string> &argv, const std::string &log_path) {
    Process p;
    std::string err;
    if (!spawn(argv, {}, log_path, {}, p, err)) return -1;
    int status = 0;
    waitpid(p.pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

namespace {
void detached(const std::vector<std::string> &argv) {
    Process p;
    std::string err;
    if (spawn(argv, {}, "/dev/null", {}, p, err)) {
        // reaped later by running() callers would be overkill: a double fork keeps no zombie.
        int code;
        for (int i = 0; i < 20 && running(p, code); ++i) usleep(5000);
    }
}
}  // namespace

void open_url(const std::string &url) { detached({"xdg-open", url}); }
void open_folder(const std::string &path) { detached({"xdg-open", path}); }

std::string pick_file(const std::string &title, const std::string &filter_name, const std::vector<std::string> &patterns,
                      const std::string &start_dir) {
    auto shq = [](const std::string &s) {
        std::string o = "'";
        for (char c : s) o += c == '\'' ? std::string("'\\''") : std::string(1, c);
        return o + "'";
    };
    std::string globs;
    for (const auto &p : patterns) globs += (globs.empty() ? "" : " ") + p;
    const std::string dir = start_dir.empty() ? std::string(".") : start_dir;
    const std::string cmds[] = {
        "zenity --file-selection --title=" + shq(title) + " --filename=" + shq(dir + "/") + " --file-filter=" +
            shq(filter_name + " | " + globs) + " 2>/dev/null",
        "kdialog --getopenfilename " + shq(dir) + " " + shq(globs + "|" + filter_name) + " --title " + shq(title) +
            " 2>/dev/null",
    };
    for (const auto &cmd : cmds) {
        FILE *f = popen(cmd.c_str(), "r");
        if (!f) continue;
        char buf[4096];
        std::string out;
        while (std::fgets(buf, sizeof buf, f)) out += buf;
        const int rc = pclose(f);
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
        if (rc == 0 && !out.empty()) return out;
        if (WIFEXITED(rc) && WEXITSTATUS(rc) == 1) return {};  // user cancelled
    }
    return {};
}

#endif

std::string timestamp() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", &tm);
    return buf;
}

std::string random_hex(int digits) {
    std::random_device rd;
    std::mt19937_64 rng((static_cast<std::uint64_t>(rd()) << 32) ^ rd() ^
                        static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
    static const char *hex = "0123456789abcdef";
    std::string s;
    for (int i = 0; i < digits; ++i) s += hex[rng() & 15];
    return s;
}

}  // namespace gt4l::platform
