// Inkeys 插件示例：Hello
//
// 这个示例覆盖骨架阶段的全部回调与宿主服务：启动、就绪、退出三个回调，
// 日志、路径、宿主信息、任务投递与定时器；主栏组件：注册两个按钮（一个 SVG 图标、
// 一个 PNG 图标），响应点击，改按钮的选中、禁用状态与栏内文字；以及声明式设置项：
// 九种条目各一例，读写取值，响应改动与按钮，改某一项的可用状态与说明文字；策略开关：
// 禁用“进入批注”与某个主栏按钮，并在不需要时解除。
// 它同时是 Inkeys 插件框架验收用的被测对象，所以带有几个“开关文件”——在本插件的数据目录
// （插件目录下的 Data\）里放一个指定名字的空文件，就会触发对应的行为。正常使用时不要放这些文件。
//
// 主栏组件：
//   counter   SVG 图标（随主题着色）。每点一次切换选中状态，并把栏内文字改成点击次数。
//   pause     PNG 图标（按原样绘制，保留透明通道）。被点后把自己禁用 5 秒，再恢复。
//
// 设置项（声明在 settings.json，界面由宿主在本插件的详情页里绘制，取值由宿主保存）：
//   greeting-enabled   开关。关闭后把 greeting 一项设为不可编辑。
//   greeting / mode / speed / count / ratio
//                      文本、下拉、滑块、整数、数字各一例。每次改动写一条带当前值的日志。
//   test               按钮。被点后把 last-test 写成当前时间，并改写自己的说明文字。
//
// 开关文件（放在 Data\ 下，内容随意）：
//   click-sleep.flag           点击回调里睡 5 秒。点击回调在插件自己的工作线程上执行，
//                              所以这期间主栏仍可正常操作。
//   fault-startup-throw.flag   启动回调里抛出 C++ 异常。SDK 的封装会接住并返回失败，
//                              宿主把插件标为出错。
//   fault-crash.flag           定时器回调里向空指针写入，制造访问冲突。宿主接住后
//                              继续运行，并立即禁用本插件。
//   fault-failfast.flag        定时器回调里调用 __fastfail。这种情况宿主拦不住，
//                              Inkeys 会崩溃，下次启动时本插件已被禁用。
//   fault-shutdown-hang.flag   退出回调里睡 60 秒，模拟卡住。宿主不会等，仍按时退出。
//   deny-annotation.flag       禁用功能点 annotation.enter（进入批注）：选择或穿透时不能开始批注，
//                              已在某个批注工具时不能切到别的批注工具。删除文件即解除。白板不受影响。
//   deny-button.flag           禁用一个主栏按钮（功能点 bar.button:<组件 ID>）：按钮灰显、点击无效。
//                              文件内容写组件的完整 ID（UTF-8，首尾空白忽略），例如 Inkeys.Bar.Eraser、
//                              Component.ShortcutButton.SystemTools.Explorer、example.hello.counter；
//                              内容为空时禁用清空按钮 Inkeys.Bar.Clean。改内容即换一个按钮，删除文件即解除。
//
// fault-crash.flag 与 fault-failfast.flag 在定时器每次触发时都检查；定时器每 2 秒
// 触发一次，共 5 次。deny-annotation.flag 与 deny-button.flag 在启动时检查一次，
// 之后每 0.5 秒检查一次（另一个定时器，一直运行）。插件停止时宿主会自动收回它的全部禁用。
#include <inkeys/plugin/plugin.hpp>

#include <intrin.h>
#include <cwchar>
#include <stdexcept>
#include <string>

namespace
{
	constexpr uint32_t kTimerIntervalMs = 2000;
	constexpr int kTimerFireLimit = 5;
	constexpr uint32_t kPauseMs = 5000;      // pause 按钮被点后禁用多久
	constexpr uint32_t kClickSleepMs = 5000; // click-sleep.flag 存在时点击回调睡多久
	constexpr uint32_t kPolicyPollMs = 500;  // 检查策略开关文件的间隔
	constexpr const wchar_t* kDefaultDeniedButton = L"Inkeys.Bar.Clean"; // deny-button.flag 内容为空时禁用的按钮

	bool FileExists(const std::wstring& path) noexcept
	{
		const DWORD attributes = GetFileAttributesW(path.c_str());
		return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
	}

	std::wstring Hex(HRESULT value)
	{
		wchar_t text[16]{};
		swprintf_s(text, L"0x%08lX", static_cast<unsigned long>(value));
		return text;
	}

	const wchar_t* EnvironmentName(const inkeys::plugin::BarClick& click) noexcept
	{
		return click.InWhiteboard() ? L"白板主栏" : L"桌面主栏";
	}

	// 读一个小文本文件（UTF-8，最多 1 KiB），去掉 BOM 与首尾空白。读不了时返回空串。
	std::wstring ReadTrimmedText(const std::wstring& path)
	{
		const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
			nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (file == INVALID_HANDLE_VALUE)
			return {};
		char buffer[1024]{};
		DWORD read = 0;
		const BOOL ok = ReadFile(file, buffer, sizeof(buffer), &read, nullptr);
		CloseHandle(file);
		if (!ok || read == 0)
			return {};
		std::string text(buffer, read);
		if (text.rfind("\xEF\xBB\xBF", 0) == 0)
			text.erase(0, 3);
		std::wstring wide;
		if (!text.empty())
		{
			const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
			if (length > 0)
			{
				wide.resize(static_cast<size_t>(length));
				MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), length);
			}
		}
		const size_t first = wide.find_first_not_of(L" \t\r\n");
		if (first == std::wstring::npos)
			return {};
		const size_t last = wide.find_last_not_of(L" \t\r\n");
		return wide.substr(first, last - first + 1);
	}

	// 数值转成文字，最多保留 4 位小数。
	std::wstring NumberText(double value)
	{
		wchar_t text[32]{};
		swprintf_s(text, L"%.4g", value);
		return text;
	}

	// 当前本地时间，形如 2026-12-13 08:30:00。
	std::wstring NowText()
	{
		SYSTEMTIME now{};
		GetLocalTime(&now);
		wchar_t text[32]{};
		swprintf_s(text, L"%04u-%02u-%02u %02u:%02u:%02u", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
		return text;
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

		RegisterBarComponents();

		// 策略开关：启动时按开关文件设一次，之后定时检查。定时器在启动回调里就可以建。
		UpdatePolicy();
		if (SetTimer(kPolicyPollMs, true, [this] { UpdatePolicy(); }) == 0)
			Log().Warn(L"创建策略开关检查定时器失败");

		// 设置项：启动回调里就可以读。各项的当前值写进日志（用户没改过时是声明里的默认值）。
		for (const wchar_t* itemId : { L"greeting-enabled", L"greeting", L"mode", L"speed", L"count", L"ratio", L"last-test" })
			Log().Info(std::wstring(L"设置项 ") + itemId + L" = " + SettingText(itemId));
		// “是否可用”只在本次运行里有效，不保存，所以每次启动都按开关的当前值设一遍。
		SetSettingEnabled(L"greeting", GetSettingBool(L"greeting-enabled", true));
	}

	// 用户在设置页改了某一项。事件是排队送达的，需要当前值时重新读取。
	// 插件自己调用 SetSetting* 不会触发这个回调。
	void OnSettingChanged(const std::wstring& itemId) override
	{
		Log().Info(L"设置项已改动：" + itemId + L" = " + SettingText(itemId));
		// 一个开关控制另一项在设置页上是否可编辑。
		if (itemId == L"greeting-enabled")
			SetSettingEnabled(L"greeting", GetSettingBool(L"greeting-enabled", true));
	}

	// 用户点了设置页上的按钮项。
	void OnSettingButton(const std::wstring& itemId) override
	{
		if (itemId != L"test")
			return;
		const std::wstring now = NowText();
		// 写另一项的值：宿主负责保存，设置页随即显示新值。
		if (!SetSettingString(L"last-test", now))
			Log().Warn(L"写入设置项 last-test 失败");
		// 改自己的说明文字（本次运行有效）。说明文字由插件给出，这里按界面语言选一种。
		const bool chinese = Language().rfind(L"zh", 0) == 0;
		SetSettingDescription(L"test", (chinese ? L"上次点击：" : L"Last clicked: ") + now);
		Log().Info(L"设置项按钮 test 被点击，已把 last-test 写成 " + now);
	}

	// 把某一项的当前值转成文字。取值方法要与条目类型对应：
	// toggle → Bool；integer → Int；slider、number → Number；select、text → String。
	std::wstring SettingText(const std::wstring& itemId) const
	{
		if (itemId == L"greeting-enabled")
			return GetSettingBool(itemId, true) ? L"true" : L"false";
		if (itemId == L"count")
			return std::to_wstring(GetSettingInt(itemId, 0));
		if (itemId == L"speed" || itemId == L"ratio")
			return NumberText(GetSettingNumber(itemId, 0.0));
		return GetSettingString(itemId, L"");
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

	// 注册主栏组件。注册之后按钮出现在设置的组件库里，由用户决定是否加入主栏。
	// 图标路径相对插件目录；图标文件随插件一起分发（见工程文件里的 InkeysPluginContent）。
	void RegisterBarComponents()
	{
		HRESULT error = S_OK;

		// SVG 图标：图里的主题占位色由宿主替换，随深浅色与选中状态变色。
		counter_ = RegisterBarComponent(L"counter", L"Hello 计数", L"Hello",
			L"每点一次切换选中状态，并在按钮下方显示点击次数。", L"icons/counter.svg",
			[this](const inkeys::plugin::BarClick& click) { OnCounterClick(click); }, &error);
		if (!counter_)
			Log().Warn(L"注册主栏组件 counter 失败，HRESULT = " + Hex(error));

		// PNG 图标：按原样绘制，透明区域透出主栏底色。
		pause_ = RegisterBarComponent(L"pause", L"Hello 暂停", L"暂停",
			L"被点击后禁用 5 秒，再自动恢复。", L"icons/pause.png",
			[this](const inkeys::plugin::BarClick& click) { OnPauseClick(click); }, &error);
		if (!pause_)
			Log().Warn(L"注册主栏组件 pause 失败，HRESULT = " + Hex(error));
	}

	// 点击回调在本插件的工作线程上执行，与其他回调不会并发，也不会卡住主栏。
	void OnCounterClick(const inkeys::plugin::BarClick& click)
	{
		++clickCount_;
		Log().Info(std::wstring(L"counter 被点击（") + EnvironmentName(click) + L"），第 " +
			std::to_wstring(clickCount_) + L" 次");
		SleepIfAsked();

		selected_ = !selected_;
		counter_.SetSelected(selected_);
		counter_.SetLabel(std::to_wstring(clickCount_));
	}

	void OnPauseClick(const inkeys::plugin::BarClick& click)
	{
		Log().Info(std::wstring(L"pause 被点击（") + EnvironmentName(click) + L"）：禁用 5 秒");
		SleepIfAsked();

		// 禁用期间按钮灰显，不会再收到点击。用一次性定时器恢复。
		pause_.SetEnabled(false);
		const uint64_t timerId = SetTimer(kPauseMs, false, [this]
		{
			pause_.SetEnabled(true);
			Log().Info(L"pause 已恢复可用");
		});
		if (timerId == 0)
			pause_.SetEnabled(true); // 定时器没建成就不禁用了，免得再也恢复不了
	}

	void SleepIfAsked()
	{
		if (!HasFlag(L"click-sleep.flag"))
			return;
		Log().Warn(L"发现 click-sleep.flag：在点击回调里睡 5 秒，这期间主栏应当照常可用");
		Sleep(kClickSleepMs);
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

	// 按开关文件禁用或解除。PolicyToken 析构或 Revoke() 即解除；插件停止时宿主也会自动收回。
	// 禁用失败（宿主没有这项能力、功能点不认识等）只记一次日志，直到开关文件被删掉或内容改变才再试。
	void UpdatePolicy()
	{
		const bool denyAnnotation = HasFlag(L"deny-annotation.flag");
		if (denyAnnotation && !annotationHandled_)
		{
			annotationHandled_ = true;
			HRESULT error = S_OK;
			annotationDeny_ = DenyFeature(INKEYS_FEATURE_ANNOTATION_ENTER, L"Hello 示例：deny-annotation.flag 存在", &error);
			if (annotationDeny_)
				Log().Info(L"已禁用进入批注（deny-annotation.flag）");
			else
				Log().Warn(L"禁用进入批注失败，HRESULT = " + Hex(error));
		}
		else if (!denyAnnotation && annotationHandled_)
		{
			annotationHandled_ = false;
			if (annotationDeny_)
				Log().Info(L"已解除进入批注的禁用");
			annotationDeny_.Revoke();
		}

		std::wstring buttonId;
		const bool denyButton = HasFlag(L"deny-button.flag");
		if (denyButton)
		{
			buttonId = ReadTrimmedText(dataDirectory_ + L"deny-button.flag");
			if (buttonId.empty())
				buttonId = kDefaultDeniedButton;
		}
		if (buttonId == deniedButtonId_)
			return;
		// 开关文件被删掉，或换了一个按钮：先解除旧的。
		if (buttonDeny_)
			Log().Info(L"已解除主栏按钮 " + deniedButtonId_ + L" 的禁用");
		buttonDeny_.Revoke();
		deniedButtonId_ = buttonId;
		if (buttonId.empty())
			return;
		HRESULT error = S_OK;
		buttonDeny_ = DenyBarButton(buttonId, L"Hello 示例：deny-button.flag 存在", &error);
		if (buttonDeny_)
			Log().Info(L"已禁用主栏按钮 " + buttonId + L"（deny-button.flag）");
		else
			Log().Warn(L"禁用主栏按钮 " + buttonId + L" 失败，HRESULT = " + Hex(error));
	}

	bool HasFlag(const wchar_t* fileName) const
	{
		return !dataDirectory_.empty() && FileExists(dataDirectory_ + fileName);
	}

	std::wstring dataDirectory_;
	uint64_t timerId_ = 0;
	int timerFireCount_ = 0;

	inkeys::plugin::BarComponent counter_;
	inkeys::plugin::BarComponent pause_;
	int clickCount_ = 0;
	bool selected_ = false;

	inkeys::plugin::PolicyToken annotationDeny_;
	bool annotationHandled_ = false; // deny-annotation.flag 已处理过（无论禁用是否成功）
	inkeys::plugin::PolicyToken buttonDeny_;
	std::wstring deniedButtonId_;     // deny-button.flag 当前对应的按钮（已处理过）；空表示没有
};

INKEYS_PLUGIN_ENTRY(HelloPlugin)
