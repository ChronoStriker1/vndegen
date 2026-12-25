#include "tjsCommHead.h"
#include <algorithm>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include <sys/stat.h>
#include "TVPSettings.h"
#include "exe_options.h"

#include "TVPWindow.h"

#include "TVPSystem.h"
#include "TVPStorage.h"
#include "TVPDebug.h"
#include "TVPMsg.h"
#include "Platform.h"
#include "PlatformView.h"
#include "PlatformFile.h"

#include "TVPCompositor.h"
#include "tjsLex.h"

TVPGlobalSettings TVPSettings;
static std::vector<ttstr> TVPProgramArguments;
static void TVPDumpOptions()
{
    std::vector<ttstr>::const_iterator i;
    ttstr options("(info) Specified option :");
    if (TVPProgramArguments.size())
    {
        for (i = TVPProgramArguments.begin(); i != TVPProgramArguments.end(); i++)
        {
            options += TJS_N(" ");
            options += *i;
        }
    }
    else
    {
        options += (const tjs_char*)TVPNone;
    }
    TVPAddImportantLog(options);
}
static ttstr TVPParseCommandLineOne(const ttstr& i)
{
    // value is specified
    const tjs_char *p, *o;
    p = o = i.c_str();
    p = TJS_strchr(p, '=');

    if (p == NULL)
    {
        return i + TJS_N("=yes");
    }

    p++;

    ttstr optname(o, (int)(p - o));
    // A quoted value is a TJS string literal, as .cf files write them.
    if (*p == TJS_N('\'') || *p == TJS_N('"'))
    {
        try
        {
            const tjs_char* q = p;
            tTJSVariant value;
            if (TJSParseString(value, &q))
                return optname + ttstr(value);
        }
        catch (...)
        {
        }
    }
    return optname + p;
}
static void TVPInitProgramArguments(int tvp_argc, char* tvp_argv[])
{
    // find options from self executable image
    bool argument_stopped = false;
    int file_argument_count = 0;
    for (tjs_int i = 1; i < tvp_argc; i++)
    {
        if (argument_stopped)
        {
            ttstr arg_name_and_value =
                TJS_N("-arg") + ttstr(file_argument_count) + TJS_N("=") + ttstr(tvp_argv[i]);
            file_argument_count++;
            TVPProgramArguments.push_back(arg_name_and_value);
        }
        else
        {
            if (tvp_argv[i][0] == TJS_N('-'))
            {
                if (tvp_argv[i][1] == TJS_N('-') && tvp_argv[i][2] == 0)
                {
                    // argument stopper
                    argument_stopped = true;
                }
                else
                {
                    ttstr value(tvp_argv[i]);
                    if (!TJS_strchr(value.c_str(), TJS_N('=')))
                        value += TJS_N("=yes");
                    TVPProgramArguments.push_back(TVPParseCommandLineOne(value));
                }
            }
        }
    }
}
static void TVPDetectRender()
{
    // SDL 渲染驱动列表（仅信息展示）
    TVPListAllRenderBackend();
    // 已注册且平台可用的渲染后端（见 core/render/backend/RenderBackend.h）
    std::vector<std::string> backends = krkrsdl3::TVPListRenderBackends();
    auto hasBackend = [&backends](const char* name)
    { return std::find(backends.begin(), backends.end(), name) != backends.end(); };
    // 选择编译后端
    tTJSVariant opt;
    TVPSettings.renderer = "software"; // 软渲染保底
    if (TVPGetCommandLine(TJS_N("-render"), &opt))
    {
        ttstr str(opt);
        if (str == TJS_N("opengl") || str == TJS_N("gl") || str == TJS_N("gpu"))
        {
            if (hasBackend("opengl"))
                TVPSettings.renderer = "opengl";
            else
                TVPAddImportantLog(ttstr(TJS_N("Renderer 'opengl' is not available, using '")) +
                                   ttstr(TVPSettings.renderer) + TJS_N("'"));
        }
        else if (str == TJS_N("vulkan") || str == TJS_N("vk"))
        {
            if (hasBackend("vulkan"))
                TVPSettings.renderer = "vulkan";
            else
                TVPAddImportantLog(ttstr(TJS_N("Renderer 'vulkan' is not available, using '")) +
                                   ttstr(TVPSettings.renderer) + TJS_N("'"));
        }
        else if (str == TJS_N("metal") || str == TJS_N("mtl"))
        {
            if (hasBackend("metal"))
                TVPSettings.renderer = "metal";
            else
                TVPAddImportantLog(ttstr(TJS_N("Renderer 'metal' is not available, using '")) +
                                   ttstr(TVPSettings.renderer) + TJS_N("'"));
        }
        else if (str == TJS_N("d3d11") || str == TJS_N("d3d"))
        {
            if (hasBackend("d3d11"))
                TVPSettings.renderer = "d3d11";
            else
                TVPAddImportantLog(ttstr(TJS_N("Renderer 'd3d11' is not available, using '")) +
                                   ttstr(TVPSettings.renderer) + TJS_N("'"));
        }
        else if (str == TJS_N("d3d12"))
        {
            if (hasBackend("d3d12"))
                TVPSettings.renderer = "d3d12";
            else
                TVPAddImportantLog(ttstr(TJS_N("Renderer 'd3d12' is not available, using '")) +
                                   ttstr(TVPSettings.renderer) + TJS_N("'"));
        }
        else if (str == TJS_N("d3d9"))
        {
            if (hasBackend("d3d9"))
                TVPSettings.renderer = "d3d9";
            else
                TVPAddImportantLog(ttstr(TJS_N("Renderer 'd3d9' is not available, using '")) +
                                   ttstr(TVPSettings.renderer) + TJS_N("'"));
        }
        else if (str == TJS_N("software") || str == TJS_N("sw"))
        {
            TVPSettings.renderer = "software";
        }
        else
        {
            TVPAddImportantLog(ttstr(TJS_N("Unknown renderer '")) + str +
                               TJS_N("', using default '") + ttstr(TVPSettings.renderer) +
                               TJS_N("'"));
        }
    }
    else
    // 未指定时自动选择
    // 默认选择（无需做任何区分，编译时已确认平台）
    // 优先判定平台相关后端，再判定通用后端
    {
        // Apple系列
        if (hasBackend("metal"))
            TVPSettings.renderer = "metal";
        // Windows系列
        else if (hasBackend("d3d11"))
            TVPSettings.renderer = "d3d11";
        else if (hasBackend("d3d12"))
            TVPSettings.renderer = "d3d12";
        else if (hasBackend("d3d9"))
            TVPSettings.renderer = "d3d9";
        // 通用系列
        else if (hasBackend("opengl"))
            TVPSettings.renderer = "opengl";
        else if (hasBackend("vulkan"))
            TVPSettings.renderer = "vulkan";
        else
            TVPSettings.renderer = "software";
    }
    TVPAddImportantLog(ttstr("Selected Render: ") + TVPSettings.renderer);

    // 初始窗口尺寸：-window=WxH（默认 1280x720）
    TVPSettings.window_width = 1280;
    TVPSettings.window_height = 720;
    if (TVPGetCommandLine(TJS_N("-window"), &opt))
    {
        ttstr str(opt);
        const tjs_char* p = str.c_str();
        int w = 0, h = 0;
        while (*p >= '0' && *p <= '9')
        {
            w = w * 10 + (*p - '0');
            p++;
        }
        if (*p == 'x' || *p == 'X')
        {
            p++;
            while (*p >= '0' && *p <= '9')
            {
                h = h * 10 + (*p - '0');
                p++;
            }
        }
        if (w > 0 && h > 0)
        {
            TVPSettings.window_width = w;
            TVPSettings.window_height = h;
            TVPAddImportantLog(ttstr("Window size: ") + ttstr(w) + TJS_N("x") + ttstr(h));
        }
        else
        {
            TVPAddImportantLog(ttstr("Invalid -window value '") + str +
                               TJS_N("', using default 1280x720"));
        }
    }

    // 垂直同步：-vsync=0/1（默认开启）
    TVPSettings.vsync = 1;
    if (TVPGetCommandLine(TJS_N("-vsync"), &opt))
    {
        ttstr str(opt);
        if (str == TJS_N("0"))
            TVPSettings.vsync = 0;
        else if (str == TJS_N("1"))
            TVPSettings.vsync = 1;
        else
            TVPAddImportantLog(ttstr(TJS_N("Invalid -vsync value '")) + str + TJS_N("', using 1"));
    }

    // 画面比例：-stretch=0/1（默认 0=保持比例 letterbox；1=拉伸铺满窗口）
    krkrsdl3::TVPSetStretchMode(false);
    if (TVPGetCommandLine(TJS_N("-stretch"), &opt))
    {
        ttstr str(opt);
        if (str == TJS_N("1"))
            krkrsdl3::TVPSetStretchMode(true);
        else if (str != TJS_N("0"))
            TVPAddImportantLog(ttstr(TJS_N("Invalid -stretch value '")) + str + TJS_N("', using 0"));
    }
}

// System.exeName is the game's .exe on Windows, and games look for files beside it, such as
// <exe>.cf. A folder can hold tools too, so the .exe that has a .cf wins, then a lone .exe.
static ttstr TVPFindGameExe(const ttstr& dir, ttstr& config)
{
    auto stem = [](std::string name, const char* ext)
    {
        for (char& c : name)
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
        size_t length = strlen(ext);
        bool matches = name.size() > length && !name.compare(name.size() - length, length, ext);
        return matches ? name.substr(0, name.size() - length) : std::string();
    };
    std::vector<std::string> exes;
    std::vector<std::string> configs;
    TVPGetLocalFileListAt(dir,
                          [&](const ttstr&, tTVPLocalFileInfo* s)
                          {
                              std::string file = s->NativeName;
                              if (!(s->Mode & S_IFREG))
                                  return;
                              if (!stem(file, ".exe").empty())
                                  exes.push_back(file);
                              else if (!stem(file, ".cf").empty())
                                  configs.push_back(file);
                          });
    std::sort(exes.begin(), exes.end());
    std::sort(configs.begin(), configs.end());
    for (const std::string& exe : exes)
        for (const std::string& cf : configs)
            if (stem(cf, ".cf") == stem(exe, ".exe"))
            {
                config = dir + ttstr(cf);
                return dir + ttstr(exe);
            }
    return exes.size() == 1 ? dir + ttstr(exes.front()) : ttstr();
}

// A folder named by a command-line option, as a native path ending in a slash. Without the option, `fallback`.
static ttstr TVPNativeFolderOption(const tjs_char* name, const ttstr& fallback)
{
    tTJSVariant value;
    if (!TVPGetCommandLine(name, &value))
        return fallback;
    ttstr folder(value);
    if (folder.GetLastChar() != TJS_N('/'))
        folder += TJS_N("/");
    return folder;
}

// Options a game's .cf may not set: VNDegen chooses the renderer, the window, the game folder,
// and the folders that stand in for AppData and Documents, and a game may not name a program
// to run. -forcelog opens krkr.console.log while options are still being read, which aborts the
// engine, and VNDegen keeps its own log.
static bool TVPConfigOptionIgnored(const ttstr& option)
{
    static const tjs_char* const ignored[] = {
        TJS_N("-render="),       TJS_N("-drawthread="), TJS_N("-window="),   TJS_N("-vsync="),
        TJS_N("-stretch="),      TJS_N("-smoothzoom="), TJS_N("-gameroot="), TJS_N("-appdatadir="),
        TJS_N("-personaldir="),  TJS_N("-exceptionexe="), TJS_N("-exceptionarg="), TJS_N("-forcelog=")};
    for (const tjs_char* name : ignored)
        if (option.StartsWith(name))
            return true;
    return false;
}

// A game's <exe>.cf holds options as on Windows: a NAME="VALUE" line each, the value a TJS
// string, and comments starting with ';'. They rank below the command line.
static void TVPApplyConfigOptions(std::istream& lines, const tjs_char* source)
{
    ttstr applied, ignored;
    std::string line;
    while (std::getline(lines, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line[0] == ';')
            continue;
        ttstr option = TVPParseCommandLineOne(ttstr("-" + line));
        if (TVPConfigOptionIgnored(option))
        {
            ignored += ttstr(TJS_N(" ")) + option;
            continue;
        }
        applied += ttstr(TJS_N(" ")) + option;
        TVPProgramArguments.push_back(option);
    }
    TVPAddImportantLog(ttstr(TJS_N("(info) Options from the ")) + source + TJS_N(" :") + applied);
    if (!ignored.IsEmpty())
        TVPAddImportantLog(ttstr(TJS_N("(info) Ignored options from the ")) + source + TJS_N(" :") + ignored);
}

static void TVPReadConfigFileOptions(const ttstr& config)
{
    std::ifstream file(config.AsStdString());
    if (file)
        TVPApplyConfigOptions(file, TJS_N(".cf file"));
}

static void TVPReadExecutableOptions(const ttstr& exe)
{
    std::string text = VNKKExecutableOptions(exe.AsStdString());
    if (text.empty())
        return;
    std::istringstream lines(text);
    TVPApplyConfigOptions(lines, TJS_N(".exe"));
}

// <exe>.cfu in the data folder holds what the game's own Display menu chose, in the .cf format. It ranks above the
// .cf, as on Windows, and may also set the smoothing and draw threads the player chose. Windows Kirikiri writes it in
// UTF-16 and escapes everything but ASCII, so dropping the byte order mark and the zero bytes reads a save from a PC.
static void TVPReadUserConfigOptions(const ttstr& exe, const ttstr& dataFolder)
{
    std::string name = exe.AsStdString();
    name = name.substr(name.rfind('/') + 1);
    name.replace(name.size() - 4, 4, ".cfu");
    std::ifstream file(TVPGetLocallyAccessibleName(dataFolder + ttstr(name)).AsStdString());
    std::string line;
    while (std::getline(file, line))
    {
        if (line.compare(0, 2, "\xff\xfe") == 0)
            line.erase(0, 2);
        line.erase(std::remove(line.begin(), line.end(), '\0'), line.end());
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line[0] == ';')
            continue;
        ttstr option = TVPParseCommandLineOne(ttstr("-" + line));
        if (option.StartsWith(TJS_N("-smoothzoom=")) ||
            (option.StartsWith(TJS_N("-drawthread=")) && !option.StartsWith(TJS_N("-drawthread=-"))) ||
            !TVPConfigOptionIgnored(option))
            TVPProgramArguments.insert(TVPProgramArguments.begin(), option);
    }
}

// A native folder path, which need not exist yet, with symbolic links resolved: the real path of its
// deepest existing folder, then the rest. Ends in a slash. Empty for a path whose deepest existing
// part is not a folder, such as a link to nowhere or a file.
static std::string TVPRealFolderPath(std::string path)
{
    std::string rest;
    for (;;)
    {
        char real[PATH_MAX];
        struct stat st;
        if (realpath(path.c_str(), real))
        {
            // realpath takes a file named with a closing slash, and no folder can be under a file.
            if (stat(real, &st) != 0 || !S_ISDIR(st.st_mode))
                return std::string();
            std::string folder = real;
            if (folder.back() != '/')
                folder += '/';
            return folder + rest;
        }
        // lstat follows a link named with a closing slash, so a link to nowhere would read as missing.
        while (path.size() > 1 && path.back() == '/')
            path.pop_back();
        if (lstat(path.c_str(), &st) == 0)
            return std::string();
        size_t slash = path.rfind('/');
        if (slash == std::string::npos)
            return std::string();
        rest = path.substr(slash + 1) + "/" + rest;
        path.erase(slash + 1);
    }
}

// The real folder a storage path names, read the way the engine reads it: a component of n dots is
// n - 1 folders up, so "..." is two. Empty when the path climbs past the root or cannot be resolved.
static std::string TVPResolveFolder(const ttstr& path)
{
    try
    {
        return TVPRealFolderPath(TVPGetLocallyAccessibleName(TVPNormalizeStorageName(path)).AsStdString());
    }
    catch (const eTJS&)
    {
        return std::string();
    }
}

// -datapath moves savedata/, as on Windows. Its macros name the game folder and the folders that
// stand in for AppData and Documents. $(vistapath) is AppData, as on Windows Vista and later, and
// Saved Games is Documents here. A relative path is in the game folder. Returns the real path of the
// folder, or an empty string for a path outside those folders once dots and symbolic links are
// resolved.
static ttstr TVPResolveDataPath(ttstr path, const ttstr& appData, const ttstr& personal)
{
    const ttstr& root = TVPNativeProjectDir;
    const std::pair<const tjs_char*, const ttstr*> macros[] = {
        {TJS_N("$(exepath)"), &root},       {TJS_N("$(personalpath)"), &personal},
        {TJS_N("$(appdatapath)"), &appData}, {TJS_N("$(vistapath)"), &appData},
        {TJS_N("$(savedgamespath)"), &personal}};
    for (const auto& [macro, folder] : macros)
        path.Replace(macro, folder->SubString(0, folder->GetLen() - 1));
    path.Replace(TJS_N("\\"), TJS_N("/"));
    if (!path.StartsWith(TJS_N("/")))
        path = root + path;
    // The path names a folder. Without a closing slash, the storage name normalizer leaves a last
    // "." or ".." unresolved.
    if (path.GetLastChar() != TJS_N('/'))
        path += TJS_N("/");
    if (path.IndexOf(TJS_N(':')) >= 0)
        return ttstr();
    // The folder the engine will write to, which must also read back as itself, as it will be when
    // the engine normalizes it again.
    std::string real = TVPResolveFolder(path);
    if (real.empty() || TVPResolveFolder(ttstr(real)) != real)
        return ttstr();
    for (const ttstr* folder : {&root, &appData, &personal})
    {
        std::string base = TVPRealFolderPath(folder->AsStdString());
        if (!base.empty() && real.compare(0, base.size(), base) == 0)
            return ttstr(real);
    }
    return ttstr();
}

bool TVPParseArguments(int argc, char* argv[])
{
    // exeName
    TVPNativeExeName = argv[0];
    TVPNativeExeDir = TVPExtractStoragePath(TVPNativeExeName);
    TVPAddImportantLog(TVPFormatMessage("(info) Exe path : %1", TVPNativeExeName));
    // args
    TVPInitProgramArguments(argc, argv);
    TVPDumpOptions();

    // datas
    TVPNativeProjectData = argv[1];
    if (TVPCheckExistentLocalFolder(TVPNativeProjectData))
    {
        // Storage names inside a folder are its path with the file name appended.
        if (TVPNativeProjectData.GetLastChar() != TJS_N('/'))
            TVPNativeProjectData += TJS_N("/");
    }
    else if (!TVPCheckExistentLocalFile(TVPNativeProjectData))
    {
        TVPAddImportantLog(TVPFormatMessage("%1 not found.", TVPNativeProjectData));
        return false;
    }
    // -gameroot names the folder that holds the game's executable. It becomes
    // System.exePath and the base for savedata/, as on Windows, wherever the
    // project data itself lives.
    tTJSVariant gameRoot;
    if (TVPGetCommandLine(TJS_N("-gameroot"), &gameRoot))
    {
        TVPNativeProjectDir = ttstr(gameRoot);
        if (TVPNativeProjectDir.GetLastChar() != TJS_N('/'))
            TVPNativeProjectDir += TJS_N("/");
        ttstr config;
        TVPNativeGameExe = TVPFindGameExe(TVPNativeProjectDir, config);
        if (!config.IsEmpty())
            TVPReadConfigFileOptions(config);
        if (!TVPNativeGameExe.IsEmpty())
            TVPReadExecutableOptions(TVPNativeGameExe);
    }
    else if (TVPCheckExistentLocalFolder(TVPNativeProjectData))
    {
        TVPNativeProjectDir = TVPNativeProjectData;
    }
    else
    {
        TVPNativeProjectDir = TVPExtractStoragePath(TVPNativeProjectData);
    }
    // TVPNormalizeStorageName->file://
    TVPProjectData = TVPNormalizeStorageName(TVPNativeProjectData);
    TVPProjectDir = TVPNormalizeStorageName(TVPNativeProjectDir);
    TVPAddImportantLog(TVPFormatMessage("(info) Game path : %1", TVPProjectData));
    // System.appDataPath and System.personalPath are the AppData and Documents folders on Windows, where some games
    // keep their saves. -appdatadir and -personaldir name the folders that stand in for them.
    ttstr nativeAppData = TVPNativeFolderOption(TJS_N("-appdatadir"), TVPNativeProjectDir);
    ttstr nativePersonal = TVPNativeFolderOption(TJS_N("-personaldir"), TVPNativeProjectDir);
    TVPAppDataDir = TVPNormalizeStorageName(nativeAppData);
    TVPPersonalDir = TVPNormalizeStorageName(nativePersonal);

    // savedata path
    TVPDataPath = TVPProjectDir + TJS_N("savedata/");
    tTJSVariant dataPathOption;
    if (TVPGetCommandLine(TJS_N("-datapath"), &dataPathOption) && !ttstr(dataPathOption).IsEmpty())
    {
        ttstr dataPath = TVPResolveDataPath(dataPathOption, nativeAppData, nativePersonal);
        if (dataPath.IsEmpty())
            TVPAddImportantLog(TVPFormatMessage("(info) Ignoring -datapath=%1, which leaves the game's folders",
                                                ttstr(dataPathOption)));
        else
            TVPDataPath = TVPNormalizeStorageName(dataPath);
    }
    TVPNativeDataPath = TVPGetLocallyAccessibleName(TVPDataPath);
    TVPAddImportantLog(TVPFormatMessage("(info) Savedata path : %1", TVPDataPath));
    if (!TVPNativeGameExe.IsEmpty())
        TVPReadUserConfigOptions(TVPNativeGameExe, TVPDataPath);
    // VNDegen never changes the screen's resolution. Games read this to tell whether their zoom options apply.
    TVPSetCommandLine(TJS_N("-fsres"), TJS_N("nochange"));

    // set log output directory
    TVPSetLogLocation(TVPNativeDataPath);

    // check CPU type
    TVPDetectCPU();

    // check render
    TVPDetectRender();

    // 其他设置
    TVPSettings.ogl_accurate_render = false;
    TVPSettings.default_font = "";
    TVPSettings.force_default_font = false;
    TVPSettings.software_draw_thread = 0;

    return true;
}
void TVPClearAllArguments()
{
    TVPProgramArguments.clear();
    TVPNativeExeName.Clear();
    TVPNativeExeDir.Clear();
    TVPNativeProjectData.Clear();
    TVPNativeProjectDir.Clear();
    TVPNativeGameExe.Clear();
    TVPNativeDataPath.Clear();
    TVPProjectData.Clear();
    TVPProjectDir.Clear();
    TVPDataPath.Clear();
    TVPAppDataDir.Clear();
    TVPPersonalDir.Clear();
}
bool TVPGetCommandLine(const tjs_char* name, tTJSVariant* value)
{
    tjs_int namelen = (tjs_int)TJS_strlen(name);
    std::vector<ttstr>::const_iterator i;
    for (i = TVPProgramArguments.begin(); i != TVPProgramArguments.end(); i++)
    {
        if (!TJS_strncmp(i->c_str(), name, namelen))
        {
            if (i->c_str()[namelen] == TJS_N('='))
            {
                // value is specified
                const tjs_char* p = i->c_str() + namelen + 1;
                if (value)
                    *value = p;
                return true;
            }
            else if (i->c_str()[namelen] == 0)
            {
                // value is not specified
                if (value)
                    *value = TJS_N("yes");
                return true;
            }
        }
    }
    return false;
}
void TVPSetCommandLine(const tjs_char* name, const ttstr& value)
{
    tjs_int namelen = (tjs_int)TJS_strlen(name);
    std::vector<ttstr>::iterator i;
    for (i = TVPProgramArguments.begin(); i != TVPProgramArguments.end(); i++)
    {
        if (!TJS_strncmp(i->c_str(), name, namelen))
        {
            if (i->c_str()[namelen] == TJS_N('=') || i->c_str()[namelen] == 0)
            {
                // value found
                *i = ttstr(i->c_str(), namelen) + TJS_N("=") + value;
                return;
            }
        }
    }

    // value not found; insert argument into front
    TVPProgramArguments.insert(TVPProgramArguments.begin(), ttstr(name) + TJS_N("=") + value);
}