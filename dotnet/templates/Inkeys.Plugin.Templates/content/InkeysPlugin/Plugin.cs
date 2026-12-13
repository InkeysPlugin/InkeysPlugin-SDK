// Inkeys 插件（C#）空白模板
//
// 由 dotnet new inkeys-plugin 生成之后，按下面几处【改这里】修改即可开始：
//   1. plugin.json：name、description、version、authors（id 与 entry.assembly 已按生成参数填好）。
//   2. 工程文件：InkeysPluginId（与 plugin.json 的 id 完全一致）、InkeysPluginClass（插件类的完整类名）。
//   3. 本文件：插件类的名字与内容。
//
// 调试：设置环境变量 INKEYS_DEBUG_EXE 指向 Inkeys.exe（或在工程旁新建 Inkeys.Plugin.user.props 设置 InkeysDebugExe），
// 再用启动配置 Inkeys 运行（Visual Studio 按 F5，或 dotnet run --launch-profile Inkeys）：
// Inkeys 会以 --plugin-dev-dir 从生成之后的插件目录加载本插件。需要先在 Inkeys 设置的“插件”页打开“第三方插件”总开关。
//
// 规则摘要（完整说明见 https://www.inkeys.top/plugin/ ）：
//   - OnStartup / OnReady / OnShutdown 都在本插件专属的工作线程上依次执行，不会并发。
//   - 回调要尽快返回；耗时工作放到自己的线程或任务里做，做完用 Post 回到工作线程。
//   - 自己创建的线程必须在 OnShutdown 里停掉，并且自己接住其中的异常：
//     插件线程上的未处理异常会让本插件被宿主隔离并禁用。
using Inkeys.Plugin;

namespace InkeysPlugin1;

// 【改这里】插件类的名字（改了之后同步修改工程文件里的 InkeysPluginClass）。
public sealed class TemplatePlugin : PluginBase
{
	// 启动：宿主的日志、配置、多语言已就绪；窗口与画布尚未创建。在这里做初始化。
	protected override void OnStartup()
	{
		// 【改这里】写自己的初始化逻辑。
		Log.Info("模板插件已启动");
	}

	// 还可以按需重写：
	//   protected override void OnReady();                                  // 宿主启动完成
	//   protected override void OnShutdown(ShutdownContext context);        // 宿主即将退出，须在 context.DeadlineMs 毫秒内返回
	//   protected override void OnSettingChanged(string itemId);            // 用户在设置页改了某一项
	//   protected override void OnSettingButton(string itemId);             // 用户点了设置页上的按钮项
}
