// Inkeys 插件空白模板
//
// 复制整个 PluginTemplate 目录后，按下面几处【改这里】修改即可开始：
//   1. plugin.json：id、name、description、version、authors，以及 entry 里的 DLL 文件名。
//   2. PluginTemplate.vcxproj：InkeysPluginId（与 plugin.json 的 id 完全一致）；
//      若把模板复制到了 SDK 仓库之外，还要改 InkeysPluginSdkPath。
//   3. 本文件：插件类的名字与内容。
//
// 规则摘要（完整说明见 https://www.inkeys.top/plugin/ ）：
//   - OnStartup / OnReady / OnShutdown 都在本插件专属的工作线程上依次执行，不会并发。
//   - 回调要尽快返回；耗时工作放到自己的线程里做，做完用 Post 回到工作线程。
//   - 自己创建的线程必须在 OnShutdown 里停掉，并且自己接住其中的异常。
#include <inkeys/plugin/plugin.hpp>

// 【改这里】插件类的名字。
class TemplatePlugin final : public inkeys::plugin::PluginBase
{
	// 启动：宿主的日志、配置、多语言已就绪；窗口与画布尚未创建。在这里做初始化。
	void OnStartup() override
	{
		// 【改这里】写自己的初始化逻辑。
		Log().Info(L"模板插件已启动");
	}

	// 还可以按需重写：
	//   void OnReady() override;                                   // 宿主启动完成
	//   void OnShutdown(const ShutdownContext& context) override;  // 宿主即将退出，须在 context.deadlineMs 毫秒内返回
};

// 生成插件 DLL 的两个导出函数。每个插件 DLL 只写一次。
// 【改这里】括号里填插件类的名字。
INKEYS_PLUGIN_ENTRY(TemplatePlugin)
