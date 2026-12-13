// 插件基类：与 C++ SDK 的 inkeys::plugin::PluginBase 对等。
using Inkeys.Plugin.Abi;
using Inkeys.Plugin.Interop;

namespace Inkeys.Plugin;

/// <summary>
/// 插件基类。派生类按需重写 <see cref="OnStartup"/>、<see cref="OnReady"/>、<see cref="OnShutdown"/>、
/// <see cref="OnSettingChanged"/>、<see cref="OnSettingButton"/>；它们都在本插件专属的工作线程上依次执行，不会并发。
/// 抛出的异常会被接住并写进日志，其中 OnStartup 抛异常视为插件初始化失败。
/// </summary>
/// <remarks>
/// <para>派生类必须有公开的无参构造函数，并在工程里用 InkeysPluginClass 属性写出它的完整类名，SDK 的生成目标据此生成入口。
/// 构造函数里不要做耗时工作，也不要调用宿主服务；真正的初始化放到 OnStartup。</para>
/// <para>主栏组件、设置项、策略开关三项服务是 0.2.0 加入的：宿主没有某项服务时，对应的方法安静地失败
/// （注册与禁用返回 null，读设置返回调用方给的默认值，写设置返回 false），不抛异常。</para>
/// <para>自己创建的线程必须在 OnShutdown 里停掉，并且自己接住其中的异常：插件线程上的未处理异常会被宿主归因到本插件并将其禁用。</para>
/// </remarks>
public abstract class PluginBase
{
	private IInkeysHost? host;
	private IInkeysPaths? paths;
	private IInkeysTasks? tasks;
	private IInkeysHostInfo? hostInfo;
	private IInkeysBar? bar;
	private IInkeysSettings? settings;
	private IInkeysPolicy? policy;
	private SettingsSinkAdapter? settingsSink;

	// 已注册的组件与生效中的禁用：由这里持有，避免垃圾回收释放包装对象时宿主把它们当作被注销或解除。
	private readonly object handleGate = new();
	private readonly HashSet<object> liveHandles = new(ReferenceEqualityComparer.Instance);

	/// <summary>日志。宿主没有日志服务时写入被忽略。可从任意线程调用。</summary>
	protected Logger Log { get; private set; } = Logger.Empty;

	/// <summary>宿主入口对象，用于取 SDK 没有封装的服务。</summary>
	protected IInkeysHost? Host => host;

	// ---------------------------------------------------------------------
	// 由入口与适配器调用，派生类不需要关心
	// ---------------------------------------------------------------------

	internal int Attach(nint hostPointer)
	{
		try
		{
			host = ComInterop.Borrow<IInkeysHost>(hostPointer);
			if (host is null)
				return HResults.E_NOINTERFACE;
			Log = new Logger(QueryService<IInkeysLog>(InkeysAbi.ServiceLog, InkeysAbi.ServiceLogVersion));
			paths = QueryService<IInkeysPaths>(InkeysAbi.ServicePaths, InkeysAbi.ServicePathsVersion);
			tasks = QueryService<IInkeysTasks>(InkeysAbi.ServiceTasks, InkeysAbi.ServiceTasksVersion);
			hostInfo = QueryService<IInkeysHostInfo>(InkeysAbi.ServiceHostInfo, InkeysAbi.ServiceHostInfoVersion);
			// 以下三项取不到就保持为空，相关方法各自降级。
			bar = QueryService<IInkeysBar>(InkeysAbi.ServiceBar, InkeysAbi.ServiceBarVersion);
			settings = QueryService<IInkeysSettings>(InkeysAbi.ServiceSettings, InkeysAbi.ServiceSettingsVersion);
			policy = QueryService<IInkeysPolicy>(InkeysAbi.ServicePolicy, InkeysAbi.ServicePolicyVersion);
			return HResults.S_OK;
		}
		catch (Exception exception)
		{
			return ComInterop.HResultOf(exception);
		}
	}

	internal int DispatchStage(uint stage)
	{
		try
		{
			if (stage == InkeysAbi.StageStartup)
			{
				// 先订阅设置项事件，再进派生类的启动回调。
				SubscribeSettings();
				OnStartup();
			}
			else if (stage == InkeysAbi.StageReady)
			{
				OnReady();
			}
			// 不认识的阶段直接忽略，保证在更新的宿主上仍能工作。
			return HResults.S_OK;
		}
		catch (Exception exception)
		{
			return Report(stage == InkeysAbi.StageStartup ? nameof(OnStartup) : stage == InkeysAbi.StageReady ? nameof(OnReady) : "OnStage", exception);
		}
	}

	internal int DispatchShutdown(uint deadlineMs)
	{
		try
		{
			OnShutdown(new ShutdownContext(deadlineMs));
			return HResults.S_OK;
		}
		catch (Exception exception)
		{
			return Report(nameof(OnShutdown), exception);
		}
	}

	internal int DispatchSettingChanged(string itemId)
	{
		try
		{
			OnSettingChanged(itemId);
			return HResults.S_OK;
		}
		catch (Exception exception)
		{
			return Report(nameof(OnSettingChanged), exception);
		}
	}

	internal int DispatchSettingButton(string itemId)
	{
		try
		{
			OnSettingButton(itemId);
			return HResults.S_OK;
		}
		catch (Exception exception)
		{
			return Report(nameof(OnSettingButton), exception);
		}
	}

	// ---------------------------------------------------------------------
	// 派生类重写的回调
	// ---------------------------------------------------------------------

	/// <summary>启动：宿主的日志、配置、多语言已就绪；窗口与画布尚未创建。在这里做初始化。</summary>
	protected virtual void OnStartup()
	{
	}

	/// <summary>就绪：宿主启动完成。</summary>
	protected virtual void OnReady()
	{
	}

	/// <summary>退出：保存数据、停掉自己的线程。必须在 <see cref="ShutdownContext.DeadlineMs"/> 毫秒内返回。</summary>
	protected virtual void OnShutdown(ShutdownContext context)
	{
	}

	/// <summary>用户在设置页改了某一项的值（插件自己写入不会触发）。事件是排队送达的，需要当前值时重新读取。</summary>
	protected virtual void OnSettingChanged(string itemId)
	{
	}

	/// <summary>用户点了设置页上的某个按钮项。</summary>
	protected virtual void OnSettingButton(string itemId)
	{
	}

	// ---------------------------------------------------------------------
	// 宿主能力
	// ---------------------------------------------------------------------

	/// <summary>
	/// 取任意宿主服务；宿主没有时返回 null。T 是 Inkeys.Plugin.Abi 里的接口类型（其 Guid 即 IID）。
	/// 返回的对象由垃圾回收释放，需要立即释放时调用 <c>((System.Runtime.InteropServices.Marshalling.ComObject)(object)service).FinalRelease()</c>。
	/// </summary>
	protected T? QueryService<T>(string name, uint version) where T : class
	{
		if (host is null)
			return null;
		Guid iid = typeof(T).GUID;
		// 失败时不碰输出参数：宿主约定失败时不交出对象，宁可漏一份引用也不重复释放。
		return host.QueryService(name, version, in iid, out nint service) >= 0 ? ComInterop.Attach<T>(service) : null;
	}

	/// <summary>本插件的 ID（即清单里的 id）。</summary>
	protected string PluginId => host is not null && host.GetPluginId(out nint value) >= 0 ? ComInterop.TakeString(value) : string.Empty;

	/// <summary>插件目录（plugin.json 所在目录），绝对路径，末尾带反斜杠。</summary>
	protected string PluginDirectory => paths is not null && paths.GetPluginDirectory(out nint value) >= 0 ? ComInterop.TakeString(value) : string.Empty;

	/// <summary>数据目录（插件目录下的 Data\），绝对路径，末尾带反斜杠。宿主保证它存在；宿主更新插件时不会动它。</summary>
	protected string DataDirectory => paths is not null && paths.GetDataDirectory(out nint value) >= 0 ? ComInterop.TakeString(value) : string.Empty;

	/// <summary>宿主版本号的数字部分；取不到时为 0.0.0。</summary>
	protected HostVersion HostVersion
	{
		get
		{
			uint major = 0, minor = 0, patch = 0;
			if (hostInfo is not null && hostInfo.GetHostVersion(out major, out minor, out patch) < 0)
				major = minor = patch = 0;
			return new HostVersion(major, minor, patch);
		}
	}

	/// <summary>当前界面语言的标记，例如 zh-CN、en-US；取不到时为空串。</summary>
	protected string Language => hostInfo is not null && hostInfo.GetLanguage(out nint value) >= 0 ? ComInterop.TakeString(value) : string.Empty;

	/// <summary>把函数投递到插件工作线程执行。可从任意线程调用。成功返回 true。</summary>
	protected bool Post(Action action)
	{
		if (tasks is null)
			return false;
		return tasks.Post(new CallbackAdapter(action, Log, "投递的任务")) >= 0;
	}

	/// <summary>创建定时器，返回定时器编号；失败返回 0。intervalMs 至少为 10；回调在插件工作线程上执行。</summary>
	protected ulong SetTimer(uint intervalMs, bool repeat, Action callback)
	{
		if (tasks is null)
			return 0;
		int result = tasks.SetTimer(intervalMs, repeat ? InkeysAbi.TimerRepeat : InkeysAbi.TimerOnce,
			new CallbackAdapter(callback, Log, "定时器回调"), out ulong timerId);
		return result >= 0 ? timerId : 0;
	}

	/// <summary>创建定时器，间隔按毫秒取整（不足 10 毫秒按 10 毫秒）。</summary>
	protected ulong SetTimer(TimeSpan interval, bool repeat, Action callback)
	{
		double milliseconds = Math.Clamp(interval.TotalMilliseconds, 10, uint.MaxValue);
		return SetTimer((uint)milliseconds, repeat, callback);
	}

	/// <summary>取消定时器。取消之后不会再有新的触发；正在执行的那一次会执行完。</summary>
	protected void CancelTimer(ulong timerId)
	{
		if (tasks is not null && timerId != 0)
			_ = tasks.CancelTimer(timerId);
	}

	// ---------------------------------------------------------------------
	// 主栏组件
	// ---------------------------------------------------------------------

	/// <summary>
	/// 注册一个主栏组件，请在 OnStartup 或之后调用。失败时返回 null（宿主没有这项能力、参数不合法、图标读不出、ID 重复、数量超限）。
	/// 注册成功后组件出现在组件库里，是否加入主栏由用户决定。
	/// </summary>
	/// <param name="localId">本地 ID：1–64 个字符，只含字母、数字、'-'、'_'；完整 ID 为“插件ID.本地ID”。</param>
	/// <param name="title">设置里组件库显示的名称，必填。</param>
	/// <param name="label">主栏按钮下方的短文字，可为空。</param>
	/// <param name="description">组件库里的说明，可为空。</param>
	/// <param name="iconPath">图标文件，相对插件目录，扩展名 .svg 或 .png。</param>
	/// <param name="onClick">点击处理，在插件工作线程上执行，不会阻塞主栏。</param>
	protected BarComponent? RegisterBarComponent(string localId, string title, string? label, string? description,
		string iconPath, Action<BarClick> onClick)
		=> RegisterBarComponent(localId, title, label, description, iconPath, onClick, out _);

	/// <summary>同上，另外通过 error 给出宿主返回的 HRESULT（宿主没有这项能力时为 E_NOINTERFACE）。</summary>
	protected unsafe BarComponent? RegisterBarComponent(string localId, string title, string? label, string? description,
		string iconPath, Action<BarClick> onClick, out int error)
	{
		error = HResults.E_NOINTERFACE;
		if (bar is null)
			return null;
		localId ??= string.Empty;
		var sink = new BarSinkAdapter(onClick, Log, localId);
		nint pointer;
		// 空的 label、description 按空指针传（宿主据此采用默认）。
		fixed (char* localIdText = localId, titleText = title ?? string.Empty, iconText = iconPath ?? string.Empty,
			labelText = string.IsNullOrEmpty(label) ? null : label,
			descriptionText = string.IsNullOrEmpty(description) ? null : description)
		{
			var desc = new InkeysBarComponentDesc
			{
				Size = (uint)sizeof(InkeysBarComponentDesc),
				LocalId = localIdText,
				Title = titleText,
				Label = labelText,
				Description = descriptionText,
				IconPath = iconText,
			};
			// 接收对象由封送代码临时持有；宿主受理时自己 AddRef。
			error = bar.RegisterComponent(&desc, sink, out pointer);
		}
		if (error < 0)
			return null;
		IInkeysBarComponent? component = ComInterop.Attach<IInkeysBarComponent>(pointer);
		if (component is null)
		{
			error = HResults.E_NOINTERFACE;
			return null;
		}
		var handle = new BarComponent(localId, component, ForgetHandle);
		KeepHandle(handle);
		return handle;
	}

	// ---------------------------------------------------------------------
	// 设置项
	// ---------------------------------------------------------------------
	// 设置项由插件目录里的声明文件给出（清单的 settings 字段），宿主负责画界面与保存。
	// 类型对应：toggle → Bool；integer → Int；slider、number → Number；select（选项的 value）、text → String。

	/// <summary>读 toggle 的值；取不到时（宿主没有这项能力、没有这一项、类型不符）返回 fallback。</summary>
	protected bool GetSettingBool(string itemId, bool fallback)
		=> settings is not null && settings.GetBool(itemId, out int value) >= 0 ? value != 0 : fallback;

	/// <summary>读 integer 的值；取不到时返回 fallback。</summary>
	protected long GetSettingInt(string itemId, long fallback)
		=> settings is not null && settings.GetInt(itemId, out long value) >= 0 ? value : fallback;

	/// <summary>读 slider、number 的值；取不到时返回 fallback。</summary>
	protected double GetSettingNumber(string itemId, double fallback)
		=> settings is not null && settings.GetNumber(itemId, out double value) >= 0 ? value : fallback;

	/// <summary>读 select（选项的 value）、text 的值；取不到时返回 fallback。</summary>
	protected string GetSettingString(string itemId, string fallback)
		=> settings is not null && settings.GetString(itemId, out nint value) >= 0 ? ComInterop.TakeString(value) : fallback;

	/// <summary>写 toggle 的值。成功返回 true；宿主没有这项能力、没有这一项、类型不符时返回 false。</summary>
	protected bool SetSettingBool(string itemId, bool value)
		=> settings is not null && settings.SetBool(itemId, value ? 1 : 0) >= 0;

	/// <summary>写 integer 的值。超出声明的范围时返回 false。</summary>
	protected bool SetSettingInt(string itemId, long value)
		=> settings is not null && settings.SetInt(itemId, value) >= 0;

	/// <summary>写 slider、number 的值。超出声明的范围时返回 false。</summary>
	protected bool SetSettingNumber(string itemId, double value)
		=> settings is not null && settings.SetNumber(itemId, value) >= 0;

	/// <summary>写 select、text 的值。不是声明里的选项、超过文本长度上限时返回 false。</summary>
	protected bool SetSettingString(string itemId, string value)
		=> settings is not null && settings.SetString(itemId, value ?? string.Empty) >= 0;

	/// <summary>某一项在设置页上是否可操作。只影响界面，本次运行有效。</summary>
	protected bool SetSettingEnabled(string itemId, bool enabled)
		=> settings is not null && settings.SetItemEnabled(itemId, enabled ? 1 : 0) >= 0;

	/// <summary>改某一项的说明文字（例如显示“已连接”），本次运行有效。</summary>
	protected bool SetSettingDescription(string itemId, string description)
		=> settings is not null && settings.SetItemDescription(itemId, description ?? string.Empty) >= 0;

	/// <summary>恢复声明里的说明文字。</summary>
	protected bool ResetSettingDescription(string itemId)
		=> settings is not null && settings.SetItemDescription(itemId, null) >= 0;

	// ---------------------------------------------------------------------
	// 策略开关
	// ---------------------------------------------------------------------

	/// <summary>
	/// 禁用一个功能点：featureId 取 <see cref="Features"/> 里的值，reason 是给用户看的一句原因（必填）。
	/// 返回的凭据 Revoke（或 Dispose）即解除；多个插件可以同时禁用同一个功能点，全部解除后才恢复。
	/// 失败时返回 null（宿主没有这项能力、不认识的功能点）。
	/// </summary>
	protected PolicyToken? DenyFeature(string featureId, string reason) => DenyFeature(featureId, reason, out _);

	/// <summary>同上，另外通过 error 给出宿主返回的 HRESULT（宿主没有这项能力时为 E_NOINTERFACE）。</summary>
	protected PolicyToken? DenyFeature(string featureId, string reason, out int error)
	{
		error = HResults.E_NOINTERFACE;
		if (policy is null)
			return null;
		featureId ??= string.Empty;
		error = policy.Deny(featureId, reason ?? string.Empty, out nint pointer);
		if (error < 0)
			return null;
		IInkeysPolicyToken? token = ComInterop.Attach<IInkeysPolicyToken>(pointer);
		if (token is null)
		{
			error = HResults.E_NOINTERFACE;
			return null;
		}
		var handle = new PolicyToken(featureId, token, ForgetHandle);
		KeepHandle(handle);
		return handle;
	}

	/// <summary>禁用一个主栏按钮，componentId 是组件的完整 ID（内置按钮或插件组件都可以）。</summary>
	protected PolicyToken? DenyBarButton(string componentId, string reason) => DenyFeature(Features.BarButton(componentId), reason, out _);

	/// <summary>同上，另外通过 error 给出宿主返回的 HRESULT。</summary>
	protected PolicyToken? DenyBarButton(string componentId, string reason, out int error)
		=> DenyFeature(Features.BarButton(componentId), reason, out error);

	// ---------------------------------------------------------------------
	// 内部
	// ---------------------------------------------------------------------

	private void SubscribeSettings()
	{
		if (settings is null || settingsSink is not null)
			return;
		var sink = new SettingsSinkAdapter(this);
		if (settings.Subscribe(sink) >= 0)
			settingsSink = sink;
	}

	private void KeepHandle(object handle)
	{
		lock (handleGate) liveHandles.Add(handle);
	}

	private void ForgetHandle(object handle)
	{
		lock (handleGate) liveHandles.Remove(handle);
	}

	private int Report(string where, Exception exception)
	{
		Log.Error($"{where} 抛出了未处理的异常：{ComInterop.Describe(exception)}");
		return ComInterop.HResultOf(exception);
	}
}
