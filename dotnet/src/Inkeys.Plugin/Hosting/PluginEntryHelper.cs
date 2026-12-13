// 托管插件入口的实现体，供生成目标生成的 Inkeys.Plugin.Generated.PluginEntry 调用。
using System.ComponentModel;
using System.Runtime.InteropServices.Marshalling;
using Inkeys.Plugin.Abi;
using Inkeys.Plugin.Interop;

namespace Inkeys.Plugin.Hosting;

/// <summary>
/// 入口函数的实现体。插件工程不需要直接使用它：SDK 的生成目标会按工程属性 InkeysPluginClass
/// 生成 <c>Inkeys.Plugin.Generated.PluginEntry</c>，其中的 <c>GetAbiVersion</c> 与 <c>Create</c> 调用这里。
/// </summary>
[EditorBrowsable(EditorBrowsableState.Never)]
public static unsafe class PluginEntryHelper
{
	/// <summary>
	/// 写出插件构建时所用的接口版本（abi.h 的 InkeysPluginGetAbiVersion）。
	/// version 指向 <see cref="InkeysPluginAbiVersion"/>；为空或 size 不足 12 时什么也不做。
	/// </summary>
	public static void GetAbiVersion(nint version)
	{
		var target = (InkeysPluginAbiVersion*)version;
		if (target == null || target->Size < (uint)sizeof(InkeysPluginAbiVersion))
			return;
		target->Major = InkeysAbi.AbiMajor;
		target->Minor = InkeysAbi.AbiMinor;
		target->Patch = InkeysAbi.AbiPatch;
		target->Reserved = 0;
	}

	/// <summary>
	/// 创建插件对象（abi.h 的 InkeysPluginCreate）。host 是 IInkeysHost*，plugin 指向接收 IInkeysPlugin* 的变量。
	/// 成功时写出已 AddRef 的插件对象并返回 S_OK；失败返回失败的 HRESULT 并写出空指针。任何托管异常都在这里接住。
	/// </summary>
	public static int Create(nint host, nint plugin, Func<PluginBase> factory)
	{
		try
		{
			if (plugin == 0)
				return HResults.E_POINTER;
			*(nint*)plugin = 0;
			if (host == 0 || factory is null)
				return HResults.E_POINTER;

			PluginBase instance = factory();
			int attached = instance.Attach(host);
			if (attached < 0)
				return attached;

			// 插件对象经源生成的 ComWrappers 暴露给宿主：返回的指针已带一份引用，归宿主所有。
			*(nint*)plugin = (nint)ComInterfaceMarshaller<IInkeysPlugin>.ConvertToUnmanaged(new PluginAdapter(instance));
			return *(nint*)plugin != 0 ? HResults.S_OK : HResults.E_NOINTERFACE;
		}
		catch (Exception exception)
		{
			return ComInterop.HResultOf(exception);
		}
	}
}
