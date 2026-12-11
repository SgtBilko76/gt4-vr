// OS glue for the launcher: paths, starting the game, file picker, opening links/folders.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gt4l::platform {

#ifdef _WIN32
constexpr bool kWindows = true;
constexpr const char *kExe = ".exe";
#else
constexpr bool kWindows = false;
constexpr const char *kExe = "";
#endif

std::string exe_path();
std::string exe_dir();
std::string join(const std::string &a, const std::string &b);
std::string file_name(const std::string &path);
std::string parent_dir(const std::string &path);
bool exists(const std::string &path);
bool is_dir(const std::string &path);
std::int64_t file_size(const std::string &path);
bool make_dirs(const std::string &path);
bool rename_path(const std::string &from, const std::string &to);
bool remove_path(const std::string &path);  // file or whole folder
bool copy_file(const std::string &from, const std::string &to);
bool writable_dir(const std::string &dir);
std::vector<std::string> list_files(const std::string &dir);  // relative paths, recursive
std::string read_text(const std::string &path);
bool write_text(const std::string &path, const std::string &text);

// Environment for the next started process: value "" removes the variable.
using Env = std::map<std::string, std::string>;

struct Process {
#ifdef _WIN32
    void *handle = nullptr;
#else
    int pid = -1;
#endif
    bool valid() const;
};

// Starts argv[0] with argv, extra env, stdout+stderr into log_path ("" = inherit), working dir cwd.
bool spawn(const std::vector<std::string> &argv, const Env &env, const std::string &log_path,
           const std::string &cwd, Process &out, std::string &error);
// True while running; when it ended, fills exit_code and releases the process.
bool running(Process &p, int &exit_code);
void terminate(Process &p);
// Runs a helper (curl, tar) hidden and waits. Returns its exit code (-1 = could not start).
int run_wait(const std::vector<std::string> &argv, const std::string &log_path = {});

void open_url(const std::string &url);
void open_folder(const std::string &path);
// Native "open file" dialog. patterns like {"*.iso", "*.ISO"}. Empty = cancelled.
std::string pick_file(const std::string &title, const std::string &filter_name,
                      const std::vector<std::string> &patterns, const std::string &start_dir);

std::string timestamp();  // "2026-12-11 10:42"
std::string random_hex(int digits);

}  // namespace gt4l::platform
