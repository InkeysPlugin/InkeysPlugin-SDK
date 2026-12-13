// Inkeys 插件示例：Hello（C#）
//
// 与 C++ 版 Hello（samples\cpp\Hello\Hello.cpp）逐项对等：启动、就绪、退出三个回调，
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
//   fault-startup-throw.flag   启动回调里抛出异常。SDK 的封装会接住并返回失败，
//                              宿主把插件标为出错。
//   fault-crash.flag           定时器回调里经原生代码向空指针附近写入，制造访问冲突（托管代码里的空引用
//                              只会变成可捕获的 NullReferenceException，不是同一回事）。与 C++ 版不同：
//                              调用链上有托管代码时，.NET 运行时把这种访问冲突当作致命错误直接结束进程，
//                              宿主拦不住（行为同 fault-failfast），Inkeys 会崩溃，下次启动时本插件已被禁用。
//   fault-failfast.flag        定时器回调里调用 Environment.FailFast。这种情况宿主拦不住，
//                              Inkeys 会崩溃，下次启动时本插件已被禁用。
//   fault-shutdown-hang.flag   退出回调里睡 60 秒，模拟卡住。宿主不会等，仍按时退出。
//   fault-thread-throw.flag    （C# 版独有）启动回调里新建一个线程，在其中抛出未处理的异常。用于验证宿主对
//                              插件自建线程上托管异常的处理：Inkeys 继续运行，本插件被隔离，下次启动时已被禁用。
//   deny-annotation.flag       禁用功能点 annotation.enter（进入批注）：选择或穿透时不能开始批注，
//                              已在某个批注工具时不能切到别的批注工具。删除文件即解除。白板不受影响。
//   deny-button.flag           禁用一个主栏按钮（功能点 bar.button:<组件 ID>）：按钮灰显、点击无效。
//                              文件内容写组件的完整 ID（UTF-8，首尾空白忽略），例如 Inkeys.Bar.Eraser、
//                              Component.ShortcutButton.SystemTools.Explorer、example.hello.csharp.counter；
//                              内容为空时禁用清空按钮 Inkeys.Bar.Clean。改内容即换一个按钮，删除文件即解除。
//
// fault-crash.flag 与 fault-failfast.flag 在定时器每次触发时都检查；定时器每 2 秒
// 触发一次，共 5 次。deny-annotation.flag 与 deny-button.flag 在启动时检查一次，
// 之后每 0.5 秒检查一次（另一个定时器，一直运行）。插件停止时宿主会自动收回它的全部禁用。
using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;
using Inkeys.Plugin;

namespace Inkeys.Samples.Hello;

public sealed class HelloPlugin : PluginBase
{
	private const uint TimerIntervalMs = 2000;
	private const int TimerFireLimit = 5;
	private const uint PauseMs = 5000;       // pause 按钮被点后禁用多久
	private const int ClickSleepMs = 5000;   // click-sleep.flag 存在时点击回调睡多久
	private const uint PolicyPollMs = 500;   // 检查策略开关文件的间隔
	private const string DefaultDeniedButton = "Inkeys.Bar.Clean"; // deny-button.flag 内容为空时禁用的按钮

	private string dataDirectory = string.Empty;
	private ulong timerId;
	private int timerFireCount;

	private BarComponent? counter;
	private BarComponent? pause;
	private int clickCount;
	private bool selected;

	private PolicyToken? annotationDeny;
	private bool annotationHandled;           // deny-annotation.flag 已处理过（无论禁用是否成功）
	private PolicyToken? buttonDeny;
	private string deniedButtonId = string.Empty; // deny-button.flag 当前对应的按钮（已处理过）；空表示没有

	protected override void OnStartup()
	{
		// 路径服务返回的目录都以反斜杠结尾，可以直接拼文件名。
		dataDirectory = DataDirectory;

		Log.Info("Hello 启动：插件 ID = " + PluginId);
		Log.Info("插件目录 = " + PluginDirectory);
		Log.Info("数据目录 = " + dataDirectory);
		Log.Info("宿主版本 = " + HostVersion + "，界面语言 = " + Language);

		if (HasFlag("fault-startup-throw.flag"))
		{
			Log.Warn("发现 fault-startup-throw.flag：在启动回调里抛出异常");
			throw new InvalidOperationException("fault-startup-throw");
		}

		if (HasFlag("fault-thread-throw.flag"))
		{
			Log.Warn("发现 fault-thread-throw.flag：在自建线程里抛出未处理的异常");
			var thread = new Thread(() => throw new InvalidOperationException("fault-thread-throw"))
			{
				IsBackground = true,
				Name = "Hello fault-thread-throw",
			};
			thread.Start();
		}

		RegisterBarComponents();

		// 策略开关：启动时按开关文件设一次，之后定时检查。定时器在启动回调里就可以建。
		UpdatePolicy();
		if (SetTimer(PolicyPollMs, true, UpdatePolicy) == 0)
			Log.Warn("创建策略开关检查定时器失败");

		// 设置项：启动回调里就可以读。各项的当前值写进日志（用户没改过时是声明里的默认值）。
		foreach (string itemId in new[] { "greeting-enabled", "greeting", "mode", "speed", "count", "ratio", "last-test" })
			Log.Info("设置项 " + itemId + " = " + SettingText(itemId));
		// “是否可用”只在本次运行里有效，不保存，所以每次启动都按开关的当前值设一遍。
		SetSettingEnabled("greeting", GetSettingBool("greeting-enabled", true));
	}

	// 用户在设置页改了某一项。事件是排队送达的，需要当前值时重新读取。
	// 插件自己调用 SetSetting* 不会触发这个回调。
	protected override void OnSettingChanged(string itemId)
	{
		Log.Info("设置项已改动：" + itemId + " = " + SettingText(itemId));
		// 一个开关控制另一项在设置页上是否可编辑。
		if (itemId == "greeting-enabled")
			SetSettingEnabled("greeting", GetSettingBool("greeting-enabled", true));
	}

	// 用户点了设置页上的按钮项。
	protected override void OnSettingButton(string itemId)
	{
		if (itemId != "test")
			return;
		string now = DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture);
		// 写另一项的值：宿主负责保存，设置页随即显示新值。
		if (!SetSettingString("last-test", now))
			Log.Warn("写入设置项 last-test 失败");
		// 改自己的说明文字（本次运行有效）。说明文字由插件给出，这里按界面语言选一种。
		bool chinese = Language.StartsWith("zh", StringComparison.Ordinal);
		SetSettingDescription("test", (chinese ? "上次点击：" : "Last clicked: ") + now);
		Log.Info("设置项按钮 test 被点击，已把 last-test 写成 " + now);
	}

	// 把某一项的当前值转成文字。取值方法要与条目类型对应：
	// toggle → Bool；integer → Int；slider、number → Number；select、text → String。
	private string SettingText(string itemId) => itemId switch
	{
		"greeting-enabled" => GetSettingBool(itemId, true) ? "true" : "false",
		"count" => GetSettingInt(itemId, 0).ToString(CultureInfo.InvariantCulture),
		"speed" or "ratio" => NumberText(GetSettingNumber(itemId, 0.0)),
		_ => GetSettingString(itemId, string.Empty),
	};

	protected override void OnReady()
	{
		Log.Info("Hello 就绪：宿主启动完成");

		// 重复定时器：回调在本插件的工作线程上执行，与其他回调不会并发。
		timerId = SetTimer(TimerIntervalMs, true, OnTimer);
		if (timerId == 0)
			Log.Warn("创建定时器失败");

		// 投递一次任务：本回调返回之后，在工作线程上执行。
		if (!Post(() => Log.Info("Post 投递的任务已执行")))
			Log.Warn("投递任务失败");
	}

	protected override void OnShutdown(ShutdownContext context)
	{
		Log.Info("Hello 退出：留给本次回调的时间 = " + context.DeadlineMs + " 毫秒");

		if (HasFlag("fault-shutdown-hang.flag"))
		{
			Log.Warn("发现 fault-shutdown-hang.flag：在退出回调里睡 60 秒");
			Thread.Sleep(60000);
		}
	}

	// 注册主栏组件。注册之后按钮出现在设置的组件库里，由用户决定是否加入主栏。
	// 图标路径相对插件目录；图标文件随插件一起分发（见工程文件里的 InkeysPluginContent）。
	private void RegisterBarComponents()
	{
		// SVG 图标：图里的主题占位色由宿主替换，随深浅色与选中状态变色。
		counter = RegisterBarComponent("counter", "Hello 计数", "Hello",
			"每点一次切换选中状态，并在按钮下方显示点击次数。", "icons/counter.svg", OnCounterClick, out int error);
		if (counter is null)
			Log.Warn("注册主栏组件 counter 失败，HRESULT = " + Hex(error));

		// PNG 图标：按原样绘制，透明区域透出主栏底色。
		pause = RegisterBarComponent("pause", "Hello 暂停", "暂停",
			"被点击后禁用 5 秒，再自动恢复。", "icons/pause.png", OnPauseClick, out error);
		if (pause is null)
			Log.Warn("注册主栏组件 pause 失败，HRESULT = " + Hex(error));
	}

	// 点击回调在本插件的工作线程上执行，与其他回调不会并发，也不会卡住主栏。
	private void OnCounterClick(BarClick click)
	{
		++clickCount;
		Log.Info("counter 被点击（" + EnvironmentName(click) + "），第 " + clickCount + " 次");
		SleepIfAsked();

		selected = !selected;
		counter?.SetSelected(selected);
		counter?.SetLabel(clickCount.ToString(CultureInfo.InvariantCulture));
	}

	private void OnPauseClick(BarClick click)
	{
		Log.Info("pause 被点击（" + EnvironmentName(click) + "）：禁用 5 秒");
		SleepIfAsked();

		// 禁用期间按钮灰显，不会再收到点击。用一次性定时器恢复。
		pause?.SetEnabled(false);
		ulong restoreTimer = SetTimer(PauseMs, false, () =>
		{
			pause?.SetEnabled(true);
			Log.Info("pause 已恢复可用");
		});
		if (restoreTimer == 0)
			pause?.SetEnabled(true); // 定时器没建成就不禁用了，免得再也恢复不了
	}

	private void SleepIfAsked()
	{
		if (!HasFlag("click-sleep.flag"))
			return;
		Log.Warn("发现 click-sleep.flag：在点击回调里睡 5 秒，这期间主栏应当照常可用");
		Thread.Sleep(ClickSleepMs);
	}

	private void OnTimer()
	{
		++timerFireCount;
		Log.Info("定时器第 " + timerFireCount + " 次触发");

		if (HasFlag("fault-crash.flag"))
		{
			Log.Warn("发现 fault-crash.flag：经原生代码向空指针附近写入");
			// 在托管代码里解引用空指针只会得到 NullReferenceException（会被 SDK 接住，变成回调失败）。
			// 要模拟原生插件那样的访问冲突，得让出错点落在原生代码里：让系统的 RtlFillMemory 往地址 0x10 写。
			// 运行时会以“Fatal error. 0xC0000005”结束进程。
			RtlFillMemory(0x10, 4, 1);
		}

		if (HasFlag("fault-failfast.flag"))
		{
			Log.Warn("发现 fault-failfast.flag：调用 Environment.FailFast");
			Environment.FailFast("fault-failfast");
		}

		if (timerFireCount >= TimerFireLimit)
		{
			// 在定时器自己的回调里取消自己：正在执行的这一次会执行完，之后不再触发。
			CancelTimer(timerId);
			timerId = 0;
			Log.Info("定时器已触发 " + TimerFireLimit + " 次，已取消");
		}
	}

	// 按开关文件禁用或解除。PolicyToken 的 Revoke() 或 Dispose() 即解除；插件停止时宿主也会自动收回。
	// 禁用失败（宿主没有这项能力、功能点不认识等）只记一次日志，直到开关文件被删掉或内容改变才再试。
	private void UpdatePolicy()
	{
		bool denyAnnotation = HasFlag("deny-annotation.flag");
		if (denyAnnotation && !annotationHandled)
		{
			annotationHandled = true;
			annotationDeny = DenyFeature(Features.AnnotationEnter, "Hello 示例：deny-annotation.flag 存在", out int error);
			if (annotationDeny is not null)
				Log.Info("已禁用进入批注（deny-annotation.flag）");
			else
				Log.Warn("禁用进入批注失败，HRESULT = " + Hex(error));
		}
		else if (!denyAnnotation && annotationHandled)
		{
			annotationHandled = false;
			if (annotationDeny is not null)
				Log.Info("已解除进入批注的禁用");
			annotationDeny?.Revoke();
			annotationDeny = null;
		}

		string buttonId = string.Empty;
		if (HasFlag("deny-button.flag"))
		{
			buttonId = ReadTrimmedText(dataDirectory + "deny-button.flag");
			if (buttonId.Length == 0)
				buttonId = DefaultDeniedButton;
		}
		if (buttonId == deniedButtonId)
			return;
		// 开关文件被删掉，或换了一个按钮：先解除旧的。
		if (buttonDeny is not null)
			Log.Info("已解除主栏按钮 " + deniedButtonId + " 的禁用");
		buttonDeny?.Revoke();
		buttonDeny = null;
		deniedButtonId = buttonId;
		if (buttonId.Length == 0)
			return;
		buttonDeny = DenyBarButton(buttonId, "Hello 示例：deny-button.flag 存在", out int buttonError);
		if (buttonDeny is not null)
			Log.Info("已禁用主栏按钮 " + buttonId + "（deny-button.flag）");
		else
			Log.Warn("禁用主栏按钮 " + buttonId + " 失败，HRESULT = " + Hex(buttonError));
	}

	private bool HasFlag(string fileName) => dataDirectory.Length != 0 && File.Exists(dataDirectory + fileName);

	private static string Hex(int value) => "0x" + value.ToString("X8", CultureInfo.InvariantCulture);

	private static string EnvironmentName(BarClick click) => click.InWhiteboard ? "白板主栏" : "桌面主栏";

	// 数值转成文字，最多保留 4 位有效数字（同 C++ 版的 %.4g）。
	private static string NumberText(double value) => value.ToString("G4", CultureInfo.InvariantCulture);

	// 读一个小文本文件（UTF-8，最多 1 KiB），去掉 BOM 与首尾空白。读不了时返回空串。
	private static string ReadTrimmedText(string path)
	{
		try
		{
			using var stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
			var buffer = new byte[1024];
			int read = stream.Read(buffer, 0, buffer.Length);
			int start = read >= 3 && buffer[0] == 0xEF && buffer[1] == 0xBB && buffer[2] == 0xBF ? 3 : 0;
			return Encoding.UTF8.GetString(buffer, start, read - start).Trim(' ', '\t', '\r', '\n');
		}
		catch (IOException)
		{
			return string.Empty;
		}
		catch (UnauthorizedAccessException)
		{
			return string.Empty;
		}
	}

	// 参数都是可直接传递的类型，DllImport 不需要封送，也不要求工程开启 unsafe。
	[DllImport("kernel32.dll", ExactSpelling = true)]
	private static extern void RtlFillMemory(nint destination, nuint length, byte fill);
}
