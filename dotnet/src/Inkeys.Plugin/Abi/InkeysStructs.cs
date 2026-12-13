// abi.h 里的结构体。布局与 abi.h 逐字段一致（顺序存放、自然对齐，size 为首字段）。
using System.Runtime.InteropServices;

namespace Inkeys.Plugin.Abi;

/// <summary>
/// 接口版本（abi.h 的 InkeysPluginAbiVersion）。布局永久冻结：12 字节，size/major/minor/patch/reserved 偏移 0/4/6/8/10。
/// </summary>
[StructLayout(LayoutKind.Sequential)]
public struct InkeysPluginAbiVersion
{
	/// <summary>调用方填 sizeof(InkeysPluginAbiVersion)，即 12。</summary>
	public uint Size;
	/// <summary>主版本。</summary>
	public ushort Major;
	/// <summary>次版本。</summary>
	public ushort Minor;
	/// <summary>修订号。</summary>
	public ushort Patch;
	/// <summary>置 0。</summary>
	public ushort Reserved;
}

/// <summary>
/// 注册一个主栏组件所需的描述（abi.h 的 InkeysBarComponentDesc）。字符串只在调用期间有效，宿主会复制。
/// 长度上限（UTF-16 码元）：title 64、label 32、description 256，超出部分截断；iconPath 按 UTF-8 编码后不超过 240 字节。
/// </summary>
[StructLayout(LayoutKind.Sequential)]
public unsafe struct InkeysBarComponentDesc
{
	/// <summary>调用方填 sizeof(InkeysBarComponentDesc)。</summary>
	public uint Size;
	/// <summary>置 0。</summary>
	public uint Reserved;
	/// <summary>本地 ID：1–64 个字符，只含字母、数字、'-'、'_'。完整 ID 为“插件ID.本地ID”。</summary>
	public char* LocalId;
	/// <summary>设置里组件库显示的名称，必填。</summary>
	public char* Title;
	/// <summary>主栏按钮下方的短文字，可为空。</summary>
	public char* Label;
	/// <summary>组件库里的说明，可为空。</summary>
	public char* Description;
	/// <summary>图标文件，相对插件目录，扩展名 .svg 或 .png，必填。</summary>
	public char* IconPath;
}

/// <summary>一次点击的信息（abi.h 的 InkeysBarClick）。</summary>
[StructLayout(LayoutKind.Sequential)]
public struct InkeysBarClick
{
	/// <summary>宿主填 sizeof(InkeysBarClick)。</summary>
	public uint Size;
	/// <summary>取 <see cref="InkeysAbi.BarEnvironmentDesktop"/> 或 <see cref="InkeysAbi.BarEnvironmentWhiteboard"/>。</summary>
	public uint Environment;
}
