// Inkeys 插件二进制接口（ABI）
//
// 这份头文件是宿主（Inkeys.exe）与插件之间唯一的二进制约定，宿主与 SDK 引用同一份。
// 它只依赖 Windows SDK 的 <unknwn.h>，不出现任何 C++ 标准库类型。
//
// 通用规则（每一条都是约定的一部分）：
//  1. 接口都派生自 IUnknown，方法为 __stdcall，以 HRESULT 表示成败。
//  2. 字符串一律 UTF-16、以 0 结尾。传入的字符串只在本次调用期间有效，要留用必须自己复制。
//     需要返回字符串时用 IInkeysString 承载，拿到的一方负责 Release。
//  3. 带 size 字段的结构体：调用方先把 size 填成 sizeof，被调用方只读写 size 覆盖到的部分。
//  4. 异常不得越过这条边界。插件回调里抛出的 C++ 异常必须在插件内部接住（SDK 的封装已代劳）。
//  5. 线程：插件的全部回调（IInkeysPlugin 与 IInkeysCallback）都在该插件专属的工作线程上
//     依次执行，不会并发。宿主服务可以从插件的任意线程调用。
//  6. 回调应尽快返回。耗时工作请放到插件自己的线程里做，做完再用 IInkeysTasks::Post 回到工作线程。
//  7. 已发布的接口永不修改；新能力以新的服务名或新的服务版本出现。
//     插件通过 IInkeysHost::QueryService 按“名称 + 版本”取服务，取不到就说明宿主没有这项能力。
//  8. 插件 DLL 一旦加载就不会被卸载，直到进程结束。
//  9. 交给宿主的回调对象（IInkeysCallback）：宿主在受理时 AddRef（发生在调用方线程上，受理失败会当场 Release），
//     用完后在插件工作线程上 Release。插件因出错被宿主停用之后、以及退出回调返回之后，
//     宿主不再调用插件的任何代码，包括尚未释放的回调对象的 Release——这些对象随进程结束而消失。
// 10. 阶段回调（OnStage）返回失败的 HRESULT 表示插件无法继续工作：宿主把它标为出错，不再向它派发任何回调。
//     遇到不认识的阶段编号必须返回 S_OK。
// 11. 本头文件用 __declspec(uuid) 与 __uuidof，要求 MSVC 或兼容它的编译器（如 clang-cl）。
#pragma once

#include <stdint.h>
#include <unknwn.h>

// ---------------------------------------------------------------------------
// 接口版本
// ---------------------------------------------------------------------------
// 兼容判断：主版本必须相等；插件的次版本不得高于宿主的次版本；修订号不参与判断。
// 主版本为 0 期间接口尚未冻结，次版本也必须完全相等。
#define INKEYS_PLUGIN_ABI_MAJOR 0
#define INKEYS_PLUGIN_ABI_MINOR 1
#define INKEYS_PLUGIN_ABI_PATCH 0

struct InkeysPluginAbiVersion
{
	uint32_t size;     // 调用方填 sizeof(InkeysPluginAbiVersion)
	uint16_t major;
	uint16_t minor;
	uint16_t patch;
	uint16_t reserved; // 置 0
};

// ---------------------------------------------------------------------------
// 常量
// ---------------------------------------------------------------------------
// 生命周期阶段（IInkeysPlugin::OnStage 的参数）。遇到不认识的阶段应直接返回 S_OK。
#define INKEYS_STAGE_EARLY   0u // 保留：早于启动动画的阶段，当前版本不会发出
#define INKEYS_STAGE_STARTUP 1u // 启动：日志、配置、多语言已就绪；窗口与画布尚未创建
#define INKEYS_STAGE_READY   2u // 就绪：宿主启动完成

// 日志等级（IInkeysLog::Write）
#define INKEYS_LOG_DEBUG 0u
#define INKEYS_LOG_INFO  1u
#define INKEYS_LOG_WARN  2u
#define INKEYS_LOG_ERROR 3u

// 进程架构（IInkeysHostInfo::GetArchitecture）
#define INKEYS_ARCH_X86   1u
#define INKEYS_ARCH_X64   2u
#define INKEYS_ARCH_ARM64 3u

// 定时器标志（IInkeysTasks::SetTimer）
#define INKEYS_TIMER_ONCE   0u // 只触发一次
#define INKEYS_TIMER_REPEAT 1u // 按间隔重复触发，直到取消

// 服务名与版本（IInkeysHost::QueryService）
#define INKEYS_SERVICE_LOG       L"inkeys.log"
#define INKEYS_SERVICE_PATHS     L"inkeys.paths"
#define INKEYS_SERVICE_TASKS     L"inkeys.tasks"
#define INKEYS_SERVICE_HOST_INFO L"inkeys.hostinfo"

#define INKEYS_SERVICE_LOG_VERSION       1u
#define INKEYS_SERVICE_PATHS_VERSION     1u
#define INKEYS_SERVICE_TASKS_VERSION     1u
#define INKEYS_SERVICE_HOST_INFO_VERSION 1u

// ---------------------------------------------------------------------------
// 基础接口
// ---------------------------------------------------------------------------

// 只读字符串。Data 返回的指针在对象存活期间有效，以 0 结尾；Length 不含结尾的 0。
struct __declspec(uuid("546756AD-CB69-4CED-BC33-9813DE5210D7")) __declspec(novtable)
IInkeysString : public IUnknown
{
	virtual const wchar_t* STDMETHODCALLTYPE Data() = 0;
	virtual uint32_t STDMETHODCALLTYPE Length() = 0;
};

// 由插件实现的回调对象，用于投递任务与定时器。Invoke 在插件工作线程上执行。
struct __declspec(uuid("45466202-0704-414F-AE0F-82C0958B84E5")) __declspec(novtable)
IInkeysCallback : public IUnknown
{
	virtual HRESULT STDMETHODCALLTYPE Invoke() = 0;
};

// ---------------------------------------------------------------------------
// 宿主入口（宿主实现，插件持有）
// ---------------------------------------------------------------------------
struct __declspec(uuid("7AE2DA5C-3621-4626-AC1B-16F38A924E5F")) __declspec(novtable)
IInkeysHost : public IUnknown
{
	// 按“名称 + 版本”取服务。成功时 *service 是已 AddRef 的接口指针，类型由 iid 指定。
	// 宿主没有该服务或该版本时返回 E_NOINTERFACE，此时插件应当降级而不是失败。
	virtual HRESULT STDMETHODCALLTYPE QueryService(
		const wchar_t* name, uint32_t version, REFIID iid, void** service) = 0;

	// 本插件的 ID（即清单里的 id）。
	virtual HRESULT STDMETHODCALLTYPE GetPluginId(IInkeysString** id) = 0;

	// 宿主实现的接口版本。
	virtual HRESULT STDMETHODCALLTYPE GetAbiVersion(InkeysPluginAbiVersion* version) = 0;
};

// ---------------------------------------------------------------------------
// 插件对象（插件实现，宿主持有）
// ---------------------------------------------------------------------------
struct __declspec(uuid("78F6909D-7B60-45F8-8FD0-8677E8EF08CC")) __declspec(novtable)
IInkeysPlugin : public IUnknown
{
	// 生命周期阶段通知，stage 取 INKEYS_STAGE_*。返回失败的 HRESULT 表示插件无法继续工作，
	// 宿主会停止向它派发后续回调并把它标为出错。
	virtual HRESULT STDMETHODCALLTYPE OnStage(uint32_t stage) = 0;

	// 宿主即将退出。deadlineMs 是留给本次回调的时间（毫秒），超时后宿主不再等待，
	// 进程随即结束。应在这里保存数据、停掉自己的线程。
	virtual HRESULT STDMETHODCALLTYPE OnShutdown(uint32_t deadlineMs) = 0;
};

// ---------------------------------------------------------------------------
// 宿主服务
// ---------------------------------------------------------------------------

// inkeys.log v1：写入 Inkeys 的日志文件，宿主自动附上插件 ID。
struct __declspec(uuid("22BFBBF9-1F59-4476-BA63-56F2C094524E")) __declspec(novtable)
IInkeysLog : public IUnknown
{
	// level 取 INKEYS_LOG_*。message 为一行文本，不必带换行。
	virtual HRESULT STDMETHODCALLTYPE Write(uint32_t level, const wchar_t* message) = 0;
};

// inkeys.paths v1：插件相关的目录。返回的路径都是绝对路径，末尾带反斜杠。
struct __declspec(uuid("0DDF0575-8924-40DB-974F-3E39B2E47D36")) __declspec(novtable)
IInkeysPaths : public IUnknown
{
	// 插件目录（plugin.json 所在目录）。
	virtual HRESULT STDMETHODCALLTYPE GetPluginDirectory(IInkeysString** path) = 0;

	// 插件的数据目录（插件目录下的 Data\）。宿主保证它存在；宿主更新插件时不会动它。
	virtual HRESULT STDMETHODCALLTYPE GetDataDirectory(IInkeysString** path) = 0;
};

// inkeys.tasks v1：把回调投递到插件工作线程，以及定时器。
struct __declspec(uuid("7309ED06-B537-490F-A96A-0B2E050EFC1E")) __declspec(novtable)
IInkeysTasks : public IUnknown
{
	// 尽快在插件工作线程上执行一次 callback。可从任意线程调用。
	virtual HRESULT STDMETHODCALLTYPE Post(IInkeysCallback* callback) = 0;

	// 创建定时器。intervalMs 至少为 10；flags 取 INKEYS_TIMER_*。
	// 回调在插件工作线程上执行；*timerId 用于取消。
	virtual HRESULT STDMETHODCALLTYPE SetTimer(
		uint32_t intervalMs, uint32_t flags, IInkeysCallback* callback, uint64_t* timerId) = 0;

	// 取消定时器。取消之后不会再有新的触发；正在执行的那一次会执行完。
	virtual HRESULT STDMETHODCALLTYPE CancelTimer(uint64_t timerId) = 0;
};

// inkeys.hostinfo v1：宿主与环境的只读信息。
struct __declspec(uuid("0E78026B-51F5-422C-8544-AAF5CFD6C29F")) __declspec(novtable)
IInkeysHostInfo : public IUnknown
{
	// 宿主版本号的数字部分 x.y.z。
	virtual HRESULT STDMETHODCALLTYPE GetHostVersion(
		uint32_t* major, uint32_t* minor, uint32_t* patch) = 0;

	// 宿主完整的版本串（可能带后缀）。
	virtual HRESULT STDMETHODCALLTYPE GetHostVersionString(IInkeysString** version) = 0;

	// 宿主进程的架构，取 INKEYS_ARCH_*。
	virtual HRESULT STDMETHODCALLTYPE GetArchitecture(uint32_t* architecture) = 0;

	// 操作系统版本（主、次、内部版本号）。
	virtual HRESULT STDMETHODCALLTYPE GetSystemVersion(
		uint32_t* major, uint32_t* minor, uint32_t* build) = 0;

	// 当前界面语言的标记，例如 zh-CN、en-US。
	virtual HRESULT STDMETHODCALLTYPE GetLanguage(IInkeysString** languageTag) = 0;
};

// ---------------------------------------------------------------------------
// 插件 DLL 的两个导出函数
// ---------------------------------------------------------------------------
// 导出名固定，调用约定为 __cdecl（这样三种架构下导出名都不带修饰）。
// SDK 的 INKEYS_PLUGIN_ENTRY 宏会生成它们，一般不需要手写。
#define INKEYS_PLUGIN_EXPORT_GET_ABI_VERSION "InkeysPluginGetAbiVersion"
#define INKEYS_PLUGIN_EXPORT_CREATE          "InkeysPluginCreate"

// 返回插件构建时所用的接口版本。宿主在创建插件对象之前先调用它，不兼容则不再继续。
typedef void(__cdecl* InkeysPluginGetAbiVersionFn)(InkeysPluginAbiVersion* version);

// 创建插件对象。host 在插件对象存活期间有效，插件要留用须自行 AddRef。
// 成功时 *plugin 是已 AddRef 的插件对象。此函数里不要做耗时工作，也不要创建线程；
// 真正的初始化放到 OnStage(INKEYS_STAGE_STARTUP)。
typedef HRESULT(__cdecl* InkeysPluginCreateFn)(IInkeysHost* host, IInkeysPlugin** plugin);
