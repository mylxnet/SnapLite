// IFileSaveDialog 自 Vista 起提供；MinGW 头文件默认的系统版本偏低，需先声明再包含 windows.h
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include "util/SaveDialog.h"

#include <shlobj.h>
#include <shobjidl.h>

#include <cstdio>

#include "util/Logger.h"
#include "util/Paths.h"

namespace snaplite::util {
namespace {

// 不依赖 libuuid 里的符号：数值取自 shobjidl.h 的 DEFINE_GUID
constexpr GUID kClsidFileSaveDialog = {0xc0b4e2f3, 0xba21, 0x4773, {0x8d, 0xba, 0x33, 0x5e, 0xc9, 0x46, 0xeb, 0x8b}};
constexpr IID kIidFileSaveDialog = {0x84bccd23, 0x5fde, 0x4cdb, {0xae, 0xa4, 0xaf, 0x64, 0xb8, 0x3d, 0x78, 0xab}};
constexpr IID kIidShellItem = {0x43826d1e, 0xe718, 0x42ee, {0xbc, 0x55, 0xa1, 0xe2, 0x61, 0xc3, 0x7b, 0xfe}};

// SnapLite 另存为对话框专用的固定 GUID；与系统或其他程序的对话框互不共享记忆，
// 并且每次显示前都 ClearClientData()，因此不会记住上次的目录
constexpr GUID kClientGuid = {0x6f1c4a72, 0x3d5e, 0x4b08, {0x9a, 0x27, 0x51, 0xe0, 0xc3, 0x74, 0x88, 0x19}};

std::wstring g_pictures_dir_for_test;
std::wstring g_videos_dir_for_test;

// 空白字符：ASCII 空白、不间断空格、全角空格（不用 iswspace：MinGW 的 C 区域设置下结果不可靠）
bool IsSpace(wchar_t c)
{
    switch (c)
    {
    case L' ':
    case L'\t':
    case L'\n':
    case L'\v':
    case L'\f':
    case L'\r':
    case 0x00A0:
    case 0x3000:
        return true;
    default:
        return false;
    }
}

class SaveDialogImpl : public ISaveDialog
{
public:
    bool Show(HWND owner, const std::wstring& defaultName, std::wstring& path, ImageFormat& fmt) override
    {
        std::wstring chosen;
        UINT typeIndex = 0;
        if (!ShowCommon(owner, defaultName, true, chosen, &typeIndex))
            return false;
        // 文件内容必须与扩展名一致：扩展名可识别时以扩展名为准，否则按所选类型
        fmt = typeIndex == 2 ? ImageFormat::Jpeg : ImageFormat::Png;
        ImageFormat byExtension;
        if (FormatFromPath(chosen, byExtension))
            fmt = byExtension;
        path = chosen;
        return true;
    }

    // 录制用 MP4 另存为：默认文件名带 .mp4，默认目录为系统「视频」，同样不记忆上次目录
    bool ShowVideo(HWND owner, const std::wstring& defaultName, std::wstring& path) override
    {
        std::wstring chosen;
        if (!ShowCommon(owner, defaultName, false, chosen, nullptr))
            return false;
        path = chosen;
        return true;
    }

    bool LastFailed() const override { return failed_; }

private:
    // image=true：PNG / JPG、默认扩展名 png、默认目录 图片\截图；
    // image=false：MP4、默认扩展名 mp4、默认目录 系统「视频」。
    // 两种模式共用同一套 COM 样板，保证「不记忆上次目录」的策略一致。
    bool ShowCommon(HWND owner, const std::wstring& defaultName, bool image,
                    std::wstring& path, UINT* chosenType)
    {
        IFileSaveDialog* dialog = nullptr;
        HRESULT hr = CoCreateInstance(kClsidFileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, kIidFileSaveDialog,
                                      reinterpret_cast<void**>(&dialog));
        if (FAILED(hr) || !dialog)
        {
            log::ErrorW(L"创建另存为对话框失败，错误码 " + Hex(hr));
            failed_ = true;
            return false;
        }

        bool ok = false;
        failed_ = false;
        // 每一步单独检查并记录，出错时能知道是哪一步
        hr = dialog->SetOptions(FOS_STRICTFILETYPES | FOS_OVERWRITEPROMPT | FOS_NOCHANGEDIR | FOS_FORCEFILESYSTEM);
        if (FAILED(hr)) log::WarnW(L"SetOptions 失败 " + Hex(hr));
        // 不记忆上次目录：SetClientGuid / ClearClientData 失败（如从未保存过）只记警告，不中断
        HRESULT h2 = dialog->SetClientGuid(kClientGuid);
        if (FAILED(h2)) log::WarnW(L"SetClientGuid 失败 " + Hex(h2));
        else { h2 = dialog->ClearClientData(); if (FAILED(h2)) log::WarnW(L"ClearClientData 失败（可忽略） " + Hex(h2)); }
        hr = S_OK;

        // 图片模式：PNG / JPG（显示为「JPG」，规格同时接受 .jpg 和 .jpeg）
        static const COMDLG_FILTERSPEC imageTypes[] = {
            {L"PNG 图片", L"*.png"},
            {L"JPG 图片", L"*.jpg;*.jpeg"},
        };
        static const COMDLG_FILTERSPEC videoTypes[] = {
            {L"MP4 视频（H.264）", L"*.mp4"},
        };
        hr = dialog->SetFileTypes(image ? 2u : 1u, image ? imageTypes : videoTypes);
        if (FAILED(hr)) log::ErrorW(L"SetFileTypes 失败 " + Hex(hr));

        if (SUCCEEDED(hr))
        {
            hr = dialog->SetFileTypeIndex(1);
            if (FAILED(hr)) log::ErrorW(L"SetFileTypeIndex 失败 " + Hex(hr));
        }
        // 显式设置默认扩展名（不带点）：Show 前调用后，用户切换文件类型时对话框自动更新
        if (SUCCEEDED(hr))
        {
            hr = dialog->SetDefaultExtension(image ? L"png" : L"mp4");
            if (FAILED(hr)) log::ErrorW(L"SetDefaultExtension 失败 " + Hex(hr));
        }
        if (SUCCEEDED(hr))
        {
            hr = dialog->SetFileName(defaultName.c_str());
            if (FAILED(hr)) log::ErrorW(L"SetFileName 失败 " + Hex(hr));
        }

        // 默认目录：图片模式用 图片\截图，视频模式用系统「视频」；
        // 目录准备或 SetFolder 失败只记警告，仍按系统默认位置打开
        if (SUCCEEDED(hr))
        {
            const std::wstring folder = image ? DefaultSaveFolder() : DefaultVideoSaveFolder();
            if (!folder.empty())
            {
                IShellItem* item = nullptr;
                const HRESULT h3 = SHCreateItemFromParsingName(folder.c_str(), nullptr, kIidShellItem,
                                                               reinterpret_cast<void**>(&item));
                if (SUCCEEDED(h3) && item)
                {
                    const HRESULT h4 = dialog->SetFolder(item);
                    if (FAILED(h4)) log::WarnW(L"SetFolder 失败 " + Hex(h4));
                    item->Release();
                }
                else
                {
                    log::WarnW(L"创建默认保存目录项失败 " + Hex(h3));
                }
            }
        }

        if (SUCCEEDED(hr))
        {
            hr = dialog->Show(owner);
            if (FAILED(hr) && hr != HRESULT_FROM_WIN32(ERROR_CANCELLED)) log::ErrorW(L"Show 失败 " + Hex(hr));
        }
        if (SUCCEEDED(hr))
        {
            IShellItem* result = nullptr;
            hr = dialog->GetResult(&result);
            if (SUCCEEDED(hr))
            {
                PWSTR name = nullptr;
                hr = result->GetDisplayName(SIGDN_FILESYSPATH, &name);
                if (SUCCEEDED(hr))
                {
                    path = name;
                    CoTaskMemFree(name);
                }
                result->Release();
            }
        }
        if (SUCCEEDED(hr))
        {
            // 视频模式只有一种类型，无需查询；图片模式用所选类型决定默认编码格式
            if (chosenType)
            {
                UINT chosen = 0;
                hr = dialog->GetFileTypeIndex(&chosen);
                if (SUCCEEDED(hr)) { *chosenType = chosen; ok = true; }
            }
            else
            {
                ok = true;
            }
        }

        if (!ok && hr != HRESULT_FROM_WIN32(ERROR_CANCELLED))
        {
            failed_ = true;
            log::ErrorW(L"另存为对话框失败，错误码 " + Hex(hr));
        }
        dialog->Release();
        return ok;
    }

    bool failed_ = false;
    static std::wstring Hex(HRESULT hr)
    {
        wchar_t buf[16]{};
        std::swprintf(buf, 16, L"0x%08lX", static_cast<unsigned long>(hr));
        return buf;
    }
};

} // namespace

std::wstring DefaultSaveName(const SYSTEMTIME& t)
{
    wchar_t buf[64]{};
    std::swprintf(buf, 64, L"SnapLite_%04d%02d%02d_%02d%02d%02d.png",
                  t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return buf;
}

std::wstring DefaultVideoSaveName(const SYSTEMTIME& t)
{
    wchar_t buf[64]{};
    std::swprintf(buf, 64, L"SnapLite_%04d%02d%02d_%02d%02d%02d.mp4",
                  t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return buf;
}

void SetPicturesDirForTest(const std::wstring& root)
{
    g_pictures_dir_for_test = root;
}

void SetVideosDirForTest(const std::wstring& root)
{
    g_videos_dir_for_test = root;
}

std::wstring DefaultSaveFolder()
{
    std::wstring pictures = g_pictures_dir_for_test;
    if (pictures.empty())
    {
        wchar_t buf[MAX_PATH]{};
        const HRESULT hr = SHGetFolderPathW(nullptr, CSIDL_MYPICTURES | CSIDL_FLAG_CREATE, nullptr,
                                            SHGFP_TYPE_CURRENT, buf);
        if (FAILED(hr) || buf[0] == L'\0')
        {
            log::WarnW(L"获取系统图片目录失败，保存对话框使用系统默认位置");
            return {};
        }
        pictures = buf;
    }

    // 去掉末尾分隔符（盘符根目录如 F:\ 保留）
    while (pictures.size() > 3 && (pictures.back() == L'\\' || pictures.back() == L'/'))
        pictures.pop_back();
    if (pictures.empty())
        return {};

    const std::wstring shots = pictures + L"\\截图";
    if (paths::EnsureDir(shots))
    {
        // EnsureDir 把同名文件占位也视为已存在，这里再确认确实是目录
        const DWORD attr = GetFileAttributesW(shots.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY))
            return shots;
    }

    // 子目录创建失败：退回图片根目录；根目录也不存在时放弃（使用系统默认位置）
    if (paths::FileExists(pictures))
    {
        log::WarnW(L"创建默认截图目录失败，退回图片目录：" + shots);
        return pictures;
    }
    log::WarnW(L"默认保存目录不可用：" + shots);
    return {};
}

std::wstring DefaultVideoSaveFolder()
{
    std::wstring videos = g_videos_dir_for_test;
    if (videos.empty())
    {
        wchar_t buf[MAX_PATH]{};
        const HRESULT hr = SHGetFolderPathW(nullptr, CSIDL_MYVIDEO | CSIDL_FLAG_CREATE, nullptr,
                                            SHGFP_TYPE_CURRENT, buf);
        if (FAILED(hr) || buf[0] == L'\0')
        {
            log::WarnW(L"获取系统视频目录失败，保存对话框使用系统默认位置");
            return {};
        }
        videos = buf;
    }

    // 去掉末尾分隔符（盘符根目录如 F:\ 保留）
    while (videos.size() > 3 && (videos.back() == L'\\' || videos.back() == L'/'))
        videos.pop_back();
    if (videos.empty())
        return {};

    // 目录不存在时创建（CSIDL_FLAG_CREATE 已保证系统目录存在，注入的测试目录仍需处理）；
    // EnsureDir 会把同名文件占位也视为已存在，因此再确认确实是目录
    if (paths::EnsureDir(videos))
    {
        const DWORD attr = GetFileAttributesW(videos.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY))
            return videos;
    }
    log::WarnW(L"默认视频目录不可用，保存对话框使用系统默认位置：" + videos);
    return {};
}

bool IsValidFileName(const std::wstring& name)
{
    if (name.empty())
        return false;

    for (wchar_t c : name)
    {
        // 控制字符
        if (c < 0x20 || c == 0x7F)
            return false;
        // \ / : * ? " < > |
        switch (c)
        {
        case L'\\':
        case L'/':
        case L':':
        case L'*':
        case L'?':
        case L'"':
        case L'<':
        case L'>':
        case L'|':
            return false;
        default:
            break;
        }
    }

    // 空白名、只有扩展名（如 ".png"）：第一个点之前没有非空白字符
    const size_t dot = name.find(L'.');
    const size_t stemEnd = dot == std::wstring::npos ? name.size() : dot;
    bool hasStem = false;
    for (size_t i = 0; i < stemEnd; ++i)
    {
        if (!IsSpace(name[i]))
        {
            hasStem = true;
            break;
        }
    }
    if (!hasStem)
        return false;

    // 保留名：不区分大小写；带扩展名时也按第一个点之前的部分判断（如 CON.png）
    static const wchar_t* const reserved[] = {
        L"CON", L"PRN", L"AUX", L"NUL",
        L"COM1", L"COM2", L"COM3", L"COM4", L"COM5", L"COM6", L"COM7", L"COM8", L"COM9",
        L"LPT1", L"LPT2", L"LPT3", L"LPT4", L"LPT5", L"LPT6", L"LPT7", L"LPT8", L"LPT9",
    };
    const std::wstring stem = name.substr(0, stemEnd);
    for (const wchar_t* name2 : reserved)
    {
        if (_wcsicmp(stem.c_str(), name2) == 0)
            return false;
    }
    return true;
}

ISaveDialog& SystemSaveDialog()
{
    static SaveDialogImpl instance;
    return instance;
}

} // namespace snaplite::util
