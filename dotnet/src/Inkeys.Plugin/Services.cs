// 宿主服务的薄封装：日志、主栏组件句柄、策略凭据，以及几个小类型。
using Inkeys.Plugin.Abi;
using Inkeys.Plugin.Interop;

namespace Inkeys.Plugin;

/// <summary>日志等级，对应 abi.h 的 INKEYS_LOG_*。</summary>
public enum LogLevel : uint
{
	/// <summary>调试。</summary>
	Debug = InkeysAbi.LogDebug,
	/// <summary>信息。</summary>
	Info = InkeysAbi.LogInfo,
	/// <summary>警告。</summary>
	Warn = InkeysAbi.LogWarn,
	/// <summary>错误。</summary>
	Error = InkeysAbi.LogError,
}

/// <summary>写入 Inkeys 的日志文件，宿主自动附上插件 ID。宿主没有日志服务时什么也不做。可从任意线程调用。</summary>
public sealed class Logger
{
	internal static readonly Logger Empty = new(null);

	private readonly IInkeysLog? log;

	internal Logger(IInkeysLog? log) => this.log = log;

	/// <summary>写一行日志，不必带换行。</summary>
	public void Write(LogLevel level, string message)
	{
		if (log is null)
			return;
		try
		{
			_ = log.Write((uint)level, message ?? string.Empty);
		}
		catch
		{
			// 写日志失败不影响调用方。
		}
	}

	/// <summary>写一行调试日志。</summary>
	public void Debug(string message) => Write(LogLevel.Debug, message);

	/// <summary>写一行信息日志。</summary>
	public void Info(string message) => Write(LogLevel.Info, message);

	/// <summary>写一行警告日志。</summary>
	public void Warn(string message) => Write(LogLevel.Warn, message);

	/// <summary>写一行错误日志。</summary>
	public void Error(string message) => Write(LogLevel.Error, message);
}

/// <summary>宿主版本号的数字部分。</summary>
/// <param name="Major">主版本。</param>
/// <param name="Minor">次版本。</param>
/// <param name="Patch">修订号。</param>
public readonly record struct HostVersion(uint Major, uint Minor, uint Patch)
{
	/// <summary>形如 x.y.z。</summary>
	public override string ToString() => $"{Major}.{Minor}.{Patch}";
}

/// <summary>退出回调的上下文。</summary>
/// <param name="DeadlineMs">留给本次回调的毫秒数，超时后宿主不再等待。</param>
public readonly record struct ShutdownContext(uint DeadlineMs);

/// <summary>主栏所在环境，对应 abi.h 的 INKEYS_BAR_ENVIRONMENT_*。</summary>
public enum BarEnvironment : uint
{
	/// <summary>桌面主栏（含放映时）。</summary>
	Desktop = InkeysAbi.BarEnvironmentDesktop,
	/// <summary>白板主栏。</summary>
	Whiteboard = InkeysAbi.BarEnvironmentWhiteboard,
}

/// <summary>一次点击的信息。</summary>
/// <param name="Environment">点击发生在哪个主栏。</param>
public readonly record struct BarClick(BarEnvironment Environment)
{
	/// <summary>是否在白板主栏上点击。</summary>
	public bool InWhiteboard => Environment == BarEnvironment.Whiteboard;
}

/// <summary>功能点（<see cref="PluginBase.DenyFeature(string, string)"/> 的 featureId）。命名规则：小写、点分，“域.动作[:对象]”。</summary>
public static class Features
{
	/// <summary>开始批注，以及在批注工具之间切换。</summary>
	public const string AnnotationEnter = InkeysAbi.FeatureAnnotationEnter;

	/// <summary>主栏按钮功能点的前缀，后接组件的完整 ID。</summary>
	public const string BarButtonPrefix = InkeysAbi.FeatureBarButtonPrefix;

	/// <summary>某个主栏按钮的功能点，componentId 是组件的完整 ID（内置按钮或插件组件都可以）。</summary>
	public static string BarButton(string componentId) => BarButtonPrefix + componentId;
}

/// <summary>
/// 已注册的主栏组件。各方法可在任意线程调用，改动在主栏的下一帧生效；已注销、插件已停止时返回 false。
/// 插件基类会一直持有已注册的组件，所以不必担心它被垃圾回收后自行注销；不再需要时调用 <see cref="Remove"/>（或 Dispose）。
/// </summary>
public sealed class BarComponent : IDisposable
{
	private readonly object gate = new();
	private readonly Action<object> onRemoved;
	private IInkeysBarComponent? component;

	internal BarComponent(string localId, IInkeysBarComponent component, Action<object> onRemoved)
	{
		LocalId = localId;
		this.component = component;
		this.onRemoved = onRemoved;
	}

	/// <summary>注册时的本地 ID。</summary>
	public string LocalId { get; }

	/// <summary>是否仍处于注册状态（没有调用过 Remove）。</summary>
	public bool IsRegistered
	{
		get { lock (gate) return component is not null; }
	}

	/// <summary>是否可点。禁用时按钮灰显且不产生点击。</summary>
	public bool SetEnabled(bool enabled)
	{
		lock (gate) return component is not null && component.SetEnabled(enabled ? 1 : 0) >= 0;
	}

	/// <summary>是否显示为选中。禁用优先于选中。</summary>
	public bool SetSelected(bool selected)
	{
		lock (gate) return component is not null && component.SetSelected(selected ? 1 : 0) >= 0;
	}

	/// <summary>改按钮下方的短文字。</summary>
	public bool SetLabel(string label)
	{
		lock (gate) return component is not null && component.SetLabel(label ?? string.Empty) >= 0;
	}

	/// <summary>恢复注册时的短文字。</summary>
	public bool ResetLabel()
	{
		lock (gate) return component is not null && component.SetLabel(null) >= 0;
	}

	/// <summary>注销：按钮从主栏与组件库消失；用户布局里的位置保留，同一 ID 再次注册时回到原位。重复调用无害。</summary>
	public void Remove()
	{
		lock (gate)
		{
			if (component is null)
				return;
			_ = component.Remove();
			ComInterop.Release(component);
			component = null;
		}
		onRemoved(this);
	}

	/// <summary>等同 <see cref="Remove"/>。</summary>
	public void Dispose() => Remove();
}

/// <summary>
/// 一次“禁用”的凭据。<see cref="Revoke"/>（或 Dispose）即解除；插件停止时宿主会自动收回全部禁用。
/// 插件基类会一直持有生效中的凭据，所以不必担心它被垃圾回收后自行解除。
/// </summary>
public sealed class PolicyToken : IDisposable
{
	private readonly object gate = new();
	private readonly Action<object> onRevoked;
	private IInkeysPolicyToken? token;

	internal PolicyToken(string featureId, IInkeysPolicyToken token, Action<object> onRevoked)
	{
		FeatureId = featureId;
		this.token = token;
		this.onRevoked = onRevoked;
	}

	/// <summary>被禁用的功能点。</summary>
	public string FeatureId { get; }

	/// <summary>是否仍持有一次生效中的禁用（没有调用过 Revoke）。</summary>
	public bool IsActive
	{
		get { lock (gate) return token is not null; }
	}

	/// <summary>解除这次禁用。重复调用无害。</summary>
	public void Revoke()
	{
		lock (gate)
		{
			if (token is null)
				return;
			_ = token.Revoke();
			ComInterop.Release(token);
			token = null;
		}
		onRevoked(this);
	}

	/// <summary>等同 <see cref="Revoke"/>。</summary>
	public void Dispose() => Revoke();
}
