#include <mcpelauncher/path_helper.h>
#include <sys/stat.h>
#include <stdexcept>
#include <cstring>
#include <cstdint>
#include <climits>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <direct.h>
#else
#include <unistd.h>
#include <pwd.h>
#endif
#ifdef __APPLE__
#include <sys/param.h>
#include <mach-o/dyld.h>
#endif

std::string const PathHelper::appDirName = "mcpelauncher";
PathHelper::PathInfo PathHelper::pathInfo;

PathHelper::PathInfo::PathInfo() {
    appDir = findAppDir();
    homeDir = findUserHome();
    if (fileExists(getWorkingDir() + "lib/" + getAbiDir() + "/libminecraftpe.so")) {
        overrideDataDir = getWorkingDir();
        return;
    }
#ifdef __APPLE__
    findAppleDirectories();
#endif
#ifdef _WIN32
    char* env = getenv("LOCALAPPDATA");
    if (env != nullptr)
        dataHome = std::string(env);
    if (dataHome.empty())
        dataHome = homeDir + "/AppData/Local";
    for (auto& c : dataHome)
        if (c == '\\')
            c = '/';
    cacheHome = dataHome + "/cache";
#else
    char* env = getenv("XDG_DATA_HOME");
    if (env != nullptr)
        dataHome = std::string(env);
    if (dataHome.empty())
        dataHome = homeDir + "/.local/share";
    env = getenv("XDG_DATA_DIRS");
    if (env != nullptr) {
        char* s = env;
        while (true) {
            char* r = strchr(s, ':');
            if (r == nullptr){
                if (strlen(s) > 0)
                    dataDirs.push_back(std::string(s));
                break;
            }
            dataDirs.push_back(std::string(s, r - s));
            s = r + 1;
        }
    } else {
        dataDirs.push_back("/usr/local/share/");
        dataDirs.push_back("/usr/share/");
    }
    env = getenv("XDG_CACHE_HOME");
    if (env != nullptr)
        cacheHome = std::string(env);
    if (cacheHome.empty())
        cacheHome = homeDir + "/.cache";
#endif
}

std::string PathHelper::findAppDir() {
#ifdef _WIN32
    std::vector<char> wbuf(32768);
    DWORD wsize = GetModuleFileNameA(nullptr, wbuf.data(), (DWORD) wbuf.size());
    if (wsize == 0 || wsize >= wbuf.size())
        return std::string();
    std::string wpath(wbuf.data(), wsize);
    for (auto& c : wpath)
        if (c == '\\')
            c = '/';
    auto wi = wpath.rfind('/');
    if (wi != std::string::npos)
        wpath.resize(wi);
    return wpath;
#else
#ifdef __APPLE__
    char buf[MAXPATHLEN];
    char tbuf[MAXPATHLEN];
    uint32_t size = sizeof(tbuf) - 1;
    if (_NSGetExecutablePath(tbuf, &size) || size <= 0)
        return std::string();
    if (!realpath(tbuf, buf))
        return std::string();
    size = strlen(buf);
#else
    char buf[PATH_MAX];
    ssize_t size = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (size <= 0)
        return std::string();
#endif
    buf[size] = '\0';
    char* dirs = strrchr(buf, '/');
    if (dirs != nullptr)
        dirs[0] = '\0';
    return std::string(buf);
#endif
}

std::string PathHelper::findUserHome() {
#ifdef _WIN32
    char* wenv = getenv("USERPROFILE");
    if (wenv == nullptr)
        wenv = getenv("HOME");
    if (wenv == nullptr)
        throw std::runtime_error("USERPROFILE not set");
    std::string wret(wenv);
    for (auto& c : wret)
        if (c == '\\')
            c = '/';
    return wret;
#else
    char* env = getenv("HOME");
    if (env != nullptr)
        return env;

    struct passwd pwd;
    int bufsize = sysconf(_SC_GETPW_R_SIZE_MAX);
    if (bufsize == -1)
        bufsize = 16384;
    char* buf = new char[bufsize];
    struct passwd *result;
    getpwuid_r(getuid(), &pwd, buf, (size_t) bufsize, &result);
    if (result == NULL)
        throw std::runtime_error("getpwuid failed");
    std::string ret(result->pw_dir);
    delete[] buf;
    return ret;
#endif
}

std::string PathHelper::getWorkingDir() {
#ifdef _WIN32
    char _cwd[4096];
    if (_getcwd(_cwd, sizeof(_cwd)) == nullptr)
        return std::string();
    std::string wcwd(_cwd);
    for (auto& c : wcwd)
        if (c == '\\')
            c = '/';
    return wcwd + "/";
#else
    char _cwd[256];
    getcwd(_cwd, 256);
    return std::string(_cwd) + "/";
#endif
}

std::string PathHelper::getParentDir(std::string const& path) {
    auto i = path.rfind('/', path.length() - 1); // we don't want to get the last / if the string ends up with a slash
    if (i == std::string::npos)
        return std::string();
    return path.substr(0, i);
}

bool PathHelper::fileExists(std::string const& path) {
    struct stat sb;
    return !stat(path.c_str(), &sb);
}

std::string PathHelper::findDataFile(std::string const& path) {
    std::string p;
    if (!pathInfo.overrideDataDir.empty()) {
        p = pathInfo.overrideDataDir + path;
        if (fileExists(p))
            return p;
    } else {
        p = pathInfo.appDir + "/" + path;
        if (fileExists(p))
            return p;
        p = pathInfo.dataHome + "/" + appDirName + "/" + path;
        if (fileExists(p))
            return p;
    }
#ifdef DEV_EXTRA_PATHS
    for (const char* p = DEV_EXTRA_PATHS, *pn = p; pn != nullptr; p = pn + 1) {
        pn = strchr(p, ':');
        std::string s (p, (pn != nullptr ? (size_t) (pn - p) : strlen(p)));
        s.push_back('/');
        s.append(path);
        if (fileExists(s))
            return s;
    }
#endif
    for (const auto& dir : pathInfo.dataDirs) {
        p = dir + "/" + appDirName + "/" + path;
        if (fileExists(p))
            return p;
    }
    p = getParentDir(pathInfo.appDir) + "/share/mcpelauncher/" + path;
    if (fileExists(p))
        return p;
    throw std::runtime_error("Failed to find data file: " + path);
}

void PathHelper::findAllDataFiles(std::string const& path, std::function<void(std::string)> f) {
    std::string p;
    if (!pathInfo.overrideDataDir.empty()) {
        p = pathInfo.overrideDataDir + path;
        if (fileExists(p))
            f(p);
    } else {
        p = pathInfo.appDir + "/" + path;
        if (fileExists(p))
            f(p);
        p = pathInfo.dataHome + "/" + appDirName + "/" + path;
        if (fileExists(p))
            f(p);
    }
#ifdef DEV_EXTRA_PATHS
    for (const char *p = DEV_EXTRA_PATHS, *pn = p; pn != nullptr; p = pn + 1) {
        pn = strchr(p, ':');
        std::string s(p, (pn != nullptr ? (size_t) (pn - p) : strlen(p)));
        s.push_back('/');
        s.append(path);
        if (fileExists(s))
            f(s);
    }
#endif
    for (const auto& dir : pathInfo.dataDirs) {
        p = dir + "/" + appDirName + "/" + path;
        if (fileExists(p))
            f(p);
    }
    p = getParentDir(pathInfo.appDir) + "/share/mcpelauncher/" + path;
    if (fileExists(p))
        f(p);
}

const char *PathHelper::getAbiDir() {
#if defined(__x86_64__)
    return "x86_64";
#elif defined(__i386__)
    return "x86";
#elif defined(__aarch64__)
    return "arm64-v8a";
#elif defined(__arm__)
    return "armeabi-v7a";
#else
    return "unsupported";
#endif
}