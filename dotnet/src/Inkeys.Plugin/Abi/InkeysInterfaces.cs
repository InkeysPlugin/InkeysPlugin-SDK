// abi.h 里的接口。IID、方法顺序与参数逐项照抄 abi.h，任何改动都以 abi.h 为准。
//
// 约定：
//  - 全部方法标 [PreserveSig]，按原样返回 HRESULT（int），由封装层判断成败，不把失败变成异常。
//  - 宿主交来的接口指针（输出参数）声明为 nint，由封装层包成独占的包装对象并负责释放，
//    这样释放时机是确定的（见 Interop\ComInterop.cs）。
//  - 插件交给宿主的对象（回调、事件接收对象）声明为接口类型，由源生成的封送代码转成 COM 对象。
//  - 字符串一律 UTF-16、以 0 结尾。
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.Marshalling;

namespace Inkeys.Plugin.Abi;

/// <summary>只读字符串。Data 返回的指针在对象存活期间有效，以 0 结尾；Length 不含结尾的 0。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("546756AD-CB69-4CED-BC33-9813DE5210D7")]
public unsafe partial interface IInkeysString
{
	/// <summary>字符串内容。</summary>
	[PreserveSig] char* Data();

	/// <summary>长度（UTF-16 码元），不含结尾的 0。</summary>
	[PreserveSig] uint Length();
}

/// <summary>由插件实现的回调对象，用于投递任务与定时器。Invoke 在插件工作线程上执行。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("45466202-0704-414F-AE0F-82C0958B84E5")]
public partial interface IInkeysCallback
{
	/// <summary>执行回调。</summary>
	[PreserveSig] int Invoke();
}

/// <summary>宿主入口（宿主实现，插件持有）。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("7AE2DA5C-3621-4626-AC1B-16F38A924E5F")]
public unsafe partial interface IInkeysHost
{
	/// <summary>按“名称 + 版本”取服务。成功时 service 是已 AddRef 的接口指针；没有该服务或该版本时返回 E_NOINTERFACE。</summary>
	[PreserveSig] int QueryService(string name, uint version, in Guid iid, out nint service);

	/// <summary>本插件的 ID（输出 IInkeysString*）。</summary>
	[PreserveSig] int GetPluginId(out nint id);

	/// <summary>宿主实现的接口版本。</summary>
	[PreserveSig] int GetAbiVersion(InkeysPluginAbiVersion* version);
}

/// <summary>插件对象（插件实现，宿主持有）。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("78F6909D-7B60-45F8-8FD0-8677E8EF08CC")]
public partial interface IInkeysPlugin
{
	/// <summary>生命周期阶段通知。返回失败表示插件无法继续工作；不认识的阶段必须返回 S_OK。</summary>
	[PreserveSig] int OnStage(uint stage);

	/// <summary>宿主即将退出；deadlineMs 是留给本次回调的毫秒数。</summary>
	[PreserveSig] int OnShutdown(uint deadlineMs);
}

/// <summary>inkeys.log v1：写入 Inkeys 的日志文件，宿主自动附上插件 ID。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("22BFBBF9-1F59-4476-BA63-56F2C094524E")]
public partial interface IInkeysLog
{
	/// <summary>写一行日志；level 取 InkeysAbi.Log*。</summary>
	[PreserveSig] int Write(uint level, string message);
}

/// <summary>inkeys.paths v1：插件相关的目录。返回的路径都是绝对路径，末尾带反斜杠。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("0DDF0575-8924-40DB-974F-3E39B2E47D36")]
public partial interface IInkeysPaths
{
	/// <summary>插件目录（plugin.json 所在目录），输出 IInkeysString*。</summary>
	[PreserveSig] int GetPluginDirectory(out nint path);

	/// <summary>插件的数据目录（插件目录下的 Data\），输出 IInkeysString*。</summary>
	[PreserveSig] int GetDataDirectory(out nint path);
}

/// <summary>inkeys.tasks v1：把回调投递到插件工作线程，以及定时器。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("7309ED06-B537-490F-A96A-0B2E050EFC1E")]
public partial interface IInkeysTasks
{
	/// <summary>尽快在插件工作线程上执行一次 callback。可从任意线程调用。</summary>
	[PreserveSig] int Post(IInkeysCallback callback);

	/// <summary>创建定时器。intervalMs 至少为 10；flags 取 InkeysAbi.Timer*。</summary>
	[PreserveSig] int SetTimer(uint intervalMs, uint flags, IInkeysCallback callback, out ulong timerId);

	/// <summary>取消定时器。</summary>
	[PreserveSig] int CancelTimer(ulong timerId);
}

/// <summary>inkeys.hostinfo v1：宿主与环境的只读信息。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("0E78026B-51F5-422C-8544-AAF5CFD6C29F")]
public partial interface IInkeysHostInfo
{
	/// <summary>宿主版本号的数字部分 x.y.z。</summary>
	[PreserveSig] int GetHostVersion(out uint major, out uint minor, out uint patch);

	/// <summary>宿主完整的版本串（可能带后缀），输出 IInkeysString*。</summary>
	[PreserveSig] int GetHostVersionString(out nint version);

	/// <summary>宿主进程的架构，取 InkeysAbi.Arch*。</summary>
	[PreserveSig] int GetArchitecture(out uint architecture);

	/// <summary>操作系统版本（主、次、内部版本号）。</summary>
	[PreserveSig] int GetSystemVersion(out uint major, out uint minor, out uint build);

	/// <summary>当前界面语言的标记，例如 zh-CN、en-US，输出 IInkeysString*。</summary>
	[PreserveSig] int GetLanguage(out nint languageTag);
}

/// <summary>由插件实现：接收组件的点击。在插件工作线程上执行。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("2D3E4C72-19EF-4352-9E74-CD193C703461")]
public unsafe partial interface IInkeysBarComponentSink
{
	/// <summary>组件被点击。</summary>
	[PreserveSig] int OnClick(InkeysBarClick* click);
}

/// <summary>已注册的组件。可从任意线程调用；最后一次 Release 等同于 Remove。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("A063BF86-3A77-4046-8CF2-C57C80718F0F")]
public partial interface IInkeysBarComponent
{
	/// <summary>是否可点（BOOL）。</summary>
	[PreserveSig] int SetEnabled(int enabled);

	/// <summary>是否显示为选中（BOOL）。</summary>
	[PreserveSig] int SetSelected(int selected);

	/// <summary>改主栏按钮下方的短文字；传 null 恢复注册时的文字。</summary>
	[PreserveSig] int SetLabel(string? label);

	/// <summary>注销组件。</summary>
	[PreserveSig] int Remove();
}

/// <summary>inkeys.bar v1：主栏组件。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("44CA82A6-7245-4267-8BF8-40D113B21FD3")]
public unsafe partial interface IInkeysBar
{
	/// <summary>注册一个组件；成功时 component 输出已 AddRef 的 IInkeysBarComponent*。</summary>
	[PreserveSig] int RegisterComponent(InkeysBarComponentDesc* desc, IInkeysBarComponentSink sink, out nint component);
}

/// <summary>由插件实现：接收设置项的事件。在插件工作线程上执行。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("78362710-A93B-43FA-BF98-C8B84B5DED4C")]
public partial interface IInkeysSettingsSink
{
	/// <summary>用户在设置页改了某一项的值。</summary>
	[PreserveSig] int OnChanged(string? itemId);

	/// <summary>用户点了某个按钮项。</summary>
	[PreserveSig] int OnButton(string? itemId);
}

/// <summary>inkeys.settings v1：设置项的读写与事件。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("3844FC8A-1174-4286-95DE-4B90CD7A3563")]
public partial interface IInkeysSettings
{
	/// <summary>读 toggle 的值（BOOL）。</summary>
	[PreserveSig] int GetBool(string itemId, out int value);

	/// <summary>读 integer 的值。</summary>
	[PreserveSig] int GetInt(string itemId, out long value);

	/// <summary>读 slider、number 的值。</summary>
	[PreserveSig] int GetNumber(string itemId, out double value);

	/// <summary>读 select、text 的值，输出 IInkeysString*。</summary>
	[PreserveSig] int GetString(string itemId, out nint value);

	/// <summary>写 toggle 的值（BOOL）。</summary>
	[PreserveSig] int SetBool(string itemId, int value);

	/// <summary>写 integer 的值。</summary>
	[PreserveSig] int SetInt(string itemId, long value);

	/// <summary>写 slider、number 的值。</summary>
	[PreserveSig] int SetNumber(string itemId, double value);

	/// <summary>写 select、text 的值。</summary>
	[PreserveSig] int SetString(string itemId, string value);

	/// <summary>某一项在设置页上是否可操作（BOOL），本次运行有效。</summary>
	[PreserveSig] int SetItemEnabled(string itemId, int enabled);

	/// <summary>改某一项的说明文字；传 null 恢复声明里的说明。本次运行有效。</summary>
	[PreserveSig] int SetItemDescription(string itemId, string? description);

	/// <summary>订阅事件；再次调用即替换，传 null 取消订阅。</summary>
	[PreserveSig] int Subscribe(IInkeysSettingsSink? sink);
}

/// <summary>一次“禁用”的凭据。最后一次 Release 等同于 Revoke。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("3BA9304F-108F-4313-9178-3B6E1A859B80")]
public partial interface IInkeysPolicyToken
{
	/// <summary>解除这次禁用。重复调用无害。</summary>
	[PreserveSig] int Revoke();
}

/// <summary>inkeys.policy v1：策略开关。</summary>
[GeneratedComInterface(StringMarshalling = StringMarshalling.Utf16)]
[Guid("1477BEB6-11D5-4F6F-89E2-D8B8D31B837A")]
public partial interface IInkeysPolicy
{
	/// <summary>禁用一个功能点；成功时 token 输出已 AddRef 的 IInkeysPolicyToken*。</summary>
	[PreserveSig] int Deny(string featureId, string reason, out nint token);
}
