// 插件一侧交给宿主的 COM 对象。都由源生成的 ComWrappers 暴露给宿主，引用计数与对象身份由运行时管理。
// 每个由宿主调用的方法都先接住全部托管异常，换成失败的 HRESULT 并写一条 Error 日志：异常不得越过二进制边界。
using System.Runtime.InteropServices.Marshalling;
using Inkeys.Plugin.Abi;

namespace Inkeys.Plugin.Interop;

/// <summary>IInkeysPlugin：把阶段与退出回调转给插件基类。</summary>
[GeneratedComClass]
internal sealed partial class PluginAdapter(PluginBase owner) : IInkeysPlugin
{
	public int OnStage(uint stage) => owner.DispatchStage(stage);

	public int OnShutdown(uint deadlineMs) => owner.DispatchShutdown(deadlineMs);
}

/// <summary>IInkeysCallback：投递的任务与定时器回调。</summary>
[GeneratedComClass]
internal sealed partial class CallbackAdapter(Action action, Logger log, string where) : IInkeysCallback
{
	public int Invoke()
	{
		try
		{
			action();
			return HResults.S_OK;
		}
		catch (Exception exception)
		{
			log.Error($"{where}抛出了未处理的异常：{ComInterop.Describe(exception)}");
			return ComInterop.HResultOf(exception);
		}
	}
}

/// <summary>IInkeysBarComponentSink：主栏组件的点击。</summary>
[GeneratedComClass]
internal sealed unsafe partial class BarSinkAdapter(Action<BarClick> onClick, Logger log, string localId) : IInkeysBarComponentSink
{
	public int OnClick(InkeysBarClick* click)
	{
		try
		{
			// 只读 size 覆盖到的部分；宿主填的 size 不够时按桌面主栏处理。
			var environment = BarEnvironment.Desktop;
			if (click != null && click->Size >= (uint)sizeof(InkeysBarClick))
				environment = (BarEnvironment)click->Environment;
			onClick?.Invoke(new BarClick(environment));
			return HResults.S_OK;
		}
		catch (Exception exception)
		{
			log.Error($"主栏组件 {localId} 的点击回调抛出了未处理的异常：{ComInterop.Describe(exception)}");
			return ComInterop.HResultOf(exception);
		}
	}
}

/// <summary>IInkeysSettingsSink：把设置项事件转给插件基类。</summary>
[GeneratedComClass]
internal sealed partial class SettingsSinkAdapter(PluginBase owner) : IInkeysSettingsSink
{
	public int OnChanged(string? itemId) => itemId is null ? HResults.S_OK : owner.DispatchSettingChanged(itemId);

	public int OnButton(string? itemId) => itemId is null ? HResults.S_OK : owner.DispatchSettingButton(itemId);
}
