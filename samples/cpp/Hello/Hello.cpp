// Inkeys 插件示例：Hello
//
// 这个示例覆盖骨架阶段的全部回调与宿主服务：启动、就绪、退出三个回调，
// 日志、路径、宿主信息、任务投递与定时器。它同时是 Inkeys 插件骨架验收用的被测对象，
// 所以带有几个“故障开关”——在本插件的数据目录（插件目录下的 Data\）里放一个指定名字的
// 空文件，就会触发对应的故障。正常使用时不要放这些文件。
//
// 故障开关文件（放在 Data\ 下，内容随意）：
//   fault-startup-throw.flag   启动回调里抛出 C++ 异常。SDK 的封装会接住并返回失败，
//                              宿主把插件标为出错。
//   fault-crash.flag           定时器回调里向空指针写入，制造访问冲突。宿主接住后
//                              继续运行，并立即禁用本插件。
//   fault-failfast.flag        定时器回调里调用 __fastfail。这种情况宿主拦不住，
//                              Inkeys 会崩溃，下次启动时本插件已被禁用。
//   fault-shutdown-hang.flag   退出回调里睡 60 秒，模拟卡住。宿主不会等，仍按时退出。
//
// fault-crash.flag 与 fault-failfast.flag 在定时器每次触发时都检查；定时器每 2 秒
// 触发一次，共 5 次。
#include <inkeys/plugin/plugin.hpp>

#include <intrin.h>
#include <stdexcept>
#include <string>

namespace
{
	constexpr uint32_t kTimerIntervalMs = 2000;
	constexpr int kTimerFireLimit = 5;

	bool FileExists(const std::wstring& path) noexcept
	{
		const DWORD attributes = GetFileAttributesW(path.c_str());
		return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
	}
}

class HelloPlugin final : public inkeys::plugin::PluginBase
{
	void OnStartup() override
	{
		// 路径服务返回的目录都以反斜杠结尾，可以直接拼文件名。
		dataDirectory_ = DataDirectory();

		const auto hostVersion = GetHostVersion();
		Log().Info(L"Hello 启动：插件 ID = " + PluginId());
		Log().Info(L"插件目录 = " + PluginDirectory());
		Log().Info(L"数据目录 = " + dataDirectory_);
		Log().Info(L"宿主版本 = " + std::to_wstring(hostVersion.major) + L"." +
			std::to_wstring(hostVersion.minor) + L"." + std::to_wstring(hostVersion.patch) +
			L"，界面语言 = " + Language());

		if (HasFlag(L"fault-startup-throw.flag"))
		{
			Log().Warn(L"发现 fault-startup-throw.flag：在启动回调里抛出异常");
			throw std::runtime_error("fault-startup-throw");
		}
	}

	void OnReady() override
	{
		Log().Info(L"Hello 就绪：宿主启动完成");

		// 重复定时器：回调在本插件的工作线程上执行，与其他回调不会并发。
		timerId_ = SetTimer(kTimerIntervalMs, true, [this] { OnTimer(); });
		if (timerId_ == 0)
			Log().Warn(L"创建定时器失败");

		// 投递一次任务：本回调返回之后，在工作线程上执行。
		if (!Post([this] { Log().Info(L"Post 投递的任务已执行"); }))
			Log().Warn(L"投递任务失败");
	}

	void OnShutdown(const ShutdownContext& context) override
	{
		Log().Info(L"Hello 退出：留给本次回调的时间 = " + std::to_wstring(context.deadlineMs) + L" 毫秒");

		if (HasFlag(L"fault-shutdown-hang.flag"))
		{
			Log().Warn(L"发现 fault-shutdown-hang.flag：在退出回调里睡 60 秒");
			Sleep(60000);
		}
	}

	void OnTimer()
	{
		++timerFireCount_;
		Log().Info(L"定时器第 " + std::to_wstring(timerFireCount_) + L" 次触发");

		if (HasFlag(L"fault-crash.flag"))
		{
			Log().Warn(L"发现 fault-crash.flag：向空指针写入");
			// 用 volatile 防止编译器把这次写入优化掉。
			volatile int* volatile target = nullptr;
			*target = 1;
		}

		if (HasFlag(L"fault-failfast.flag"))
		{
			Log().Warn(L"发现 fault-failfast.flag：调用 __fastfail");
			__fastfail(7); // FAST_FAIL_FATAL_APP_EXIT
		}

		if (timerFireCount_ >= kTimerFireLimit)
		{
			// 在定时器自己的回调里取消自己：正在执行的这一次会执行完，之后不再触发。
			CancelTimer(timerId_);
			timerId_ = 0;
			Log().Info(L"定时器已触发 " + std::to_wstring(kTimerFireLimit) + L" 次，已取消");
		}
	}

	bool HasFlag(const wchar_t* fileName) const
	{
		return !dataDirectory_.empty() && FileExists(dataDirectory_ + fileName);
	}

	std::wstring dataDirectory_;
	uint64_t timerId_ = 0;
	int timerFireCount_ = 0;
};

INKEYS_PLUGIN_ENTRY(HelloPlugin)
