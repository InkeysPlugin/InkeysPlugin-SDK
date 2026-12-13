// 宿主接口指针的接管与释放，以及异常到 HRESULT 的换算。
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.Marshalling;
using Inkeys.Plugin.Abi;

namespace Inkeys.Plugin.Interop;

internal static unsafe class ComInterop
{
	// 宿主对象一律包成“独占”的包装对象（UniqueInstance）：不进全局缓存，FinalRelease 之后不会被别处复用。
	// 若走缓存，宿主新建的对象恰好复用了已释放对象的地址时，会拿到一个已经释放过的旧包装对象。
	private static readonly StrategyBasedComWrappers wrappers = new();

	/// <summary>借用一个指针：包装对象自己持有一份引用，调用方原来那份不动。</summary>
	public static T? Borrow<T>(nint pointer) where T : class
	{
		if (pointer == 0)
			return null;
		object wrapper = wrappers.GetOrCreateObjectForComInstance(pointer, CreateObjectFlags.UniqueInstance);
		// 转换时按 T 的 IID 做一次 QueryInterface；不支持就放掉包装对象。
		if (wrapper is T typed)
			return typed;
		Release(wrapper);
		return null;
	}

	/// <summary>接管一个宿主交来的、已 AddRef 的指针：包装之后放掉原来那份引用。</summary>
	public static T? Attach<T>(nint pointer) where T : class
	{
		if (pointer == 0)
			return null;
		try
		{
			return Borrow<T>(pointer);
		}
		finally
		{
			Marshal.Release(pointer);
		}
	}

	/// <summary>立即释放包装对象持有的引用，不等垃圾回收。之后不得再用这个对象。</summary>
	public static void Release(object? wrapper)
	{
		if (wrapper is ComObject comObject)
			comObject.FinalRelease();
	}

	/// <summary>把宿主返回的 IInkeysString* 转成 string 并释放它。直接按虚表调用，不建包装对象。</summary>
	public static string TakeString(nint pointer)
	{
		if (pointer == 0)
			return string.Empty;
		try
		{
			// IInkeysString 的虚表：0–2 是 IUnknown，3 是 Data，4 是 Length。__stdcall，第一个参数是 this。
			void** vtable = *(void***)pointer;
			var data = (delegate* unmanaged[Stdcall]<nint, char*>)vtable[3];
			var length = (delegate* unmanaged[Stdcall]<nint, uint>)vtable[4];
			char* text = data(pointer);
			uint count = length(pointer);
			if (text == null || count == 0)
				return string.Empty;
			return new string(text, 0, checked((int)count));
		}
		finally
		{
			Marshal.Release(pointer);
		}
	}

	/// <summary>异常换算成失败的 HRESULT：异常自带的 HResult 是失败码就用它，否则 E_FAIL。</summary>
	public static int HResultOf(Exception exception) => exception.HResult < 0 ? exception.HResult : HResults.E_FAIL;

	/// <summary>日志用的一行异常说明：类型与消息，换行换成空格。</summary>
	public static string Describe(Exception exception)
	{
		string message = exception.Message.Replace('\r', ' ').Replace('\n', ' ');
		return $"{exception.GetType().FullName}: {message}";
	}
}
