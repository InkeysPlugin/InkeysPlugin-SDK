// abi.h 里的常量。数值与 include\inkeys\plugin\abi.h 逐项一致，改动以 abi.h 为准。
namespace Inkeys.Plugin.Abi;

/// <summary>abi.h 定义的常量：接口版本、阶段、日志等级、架构、定时器标志、服务名与版本、主栏环境、功能点。</summary>
public static class InkeysAbi
{
	/// <summary>接口主版本（INKEYS_PLUGIN_ABI_MAJOR）。</summary>
	public const ushort AbiMajor = 0;
	/// <summary>接口次版本（INKEYS_PLUGIN_ABI_MINOR）。主版本为 0 期间必须与宿主完全相等。</summary>
	public const ushort AbiMinor = 2;
	/// <summary>接口修订号（INKEYS_PLUGIN_ABI_PATCH），不参与兼容判断。</summary>
	public const ushort AbiPatch = 0;

	/// <summary>保留：早于启动动画的阶段，当前版本不会发出（INKEYS_STAGE_EARLY）。</summary>
	public const uint StageEarly = 0;
	/// <summary>启动：日志、配置、多语言已就绪；窗口与画布尚未创建（INKEYS_STAGE_STARTUP）。</summary>
	public const uint StageStartup = 1;
	/// <summary>就绪：宿主启动完成（INKEYS_STAGE_READY）。</summary>
	public const uint StageReady = 2;

	/// <summary>日志等级：调试（INKEYS_LOG_DEBUG）。</summary>
	public const uint LogDebug = 0;
	/// <summary>日志等级：信息（INKEYS_LOG_INFO）。</summary>
	public const uint LogInfo = 1;
	/// <summary>日志等级：警告（INKEYS_LOG_WARN）。</summary>
	public const uint LogWarn = 2;
	/// <summary>日志等级：错误（INKEYS_LOG_ERROR）。</summary>
	public const uint LogError = 3;

	/// <summary>进程架构：32 位 x86（INKEYS_ARCH_X86）。</summary>
	public const uint ArchX86 = 1;
	/// <summary>进程架构：x64（INKEYS_ARCH_X64）。</summary>
	public const uint ArchX64 = 2;
	/// <summary>进程架构：ARM64（INKEYS_ARCH_ARM64）。</summary>
	public const uint ArchArm64 = 3;

	/// <summary>定时器只触发一次（INKEYS_TIMER_ONCE）。</summary>
	public const uint TimerOnce = 0;
	/// <summary>定时器按间隔重复触发，直到取消（INKEYS_TIMER_REPEAT）。</summary>
	public const uint TimerRepeat = 1;

	/// <summary>日志服务名（INKEYS_SERVICE_LOG）。</summary>
	public const string ServiceLog = "inkeys.log";
	/// <summary>路径服务名（INKEYS_SERVICE_PATHS）。</summary>
	public const string ServicePaths = "inkeys.paths";
	/// <summary>任务与定时器服务名（INKEYS_SERVICE_TASKS）。</summary>
	public const string ServiceTasks = "inkeys.tasks";
	/// <summary>宿主信息服务名（INKEYS_SERVICE_HOST_INFO）。</summary>
	public const string ServiceHostInfo = "inkeys.hostinfo";
	/// <summary>主栏组件服务名（INKEYS_SERVICE_BAR，0.2.0 新增）。</summary>
	public const string ServiceBar = "inkeys.bar";
	/// <summary>设置项服务名（INKEYS_SERVICE_SETTINGS，0.2.0 新增）。</summary>
	public const string ServiceSettings = "inkeys.settings";
	/// <summary>策略开关服务名（INKEYS_SERVICE_POLICY，0.2.0 新增）。</summary>
	public const string ServicePolicy = "inkeys.policy";

	/// <summary>日志服务版本。</summary>
	public const uint ServiceLogVersion = 1;
	/// <summary>路径服务版本。</summary>
	public const uint ServicePathsVersion = 1;
	/// <summary>任务与定时器服务版本。</summary>
	public const uint ServiceTasksVersion = 1;
	/// <summary>宿主信息服务版本。</summary>
	public const uint ServiceHostInfoVersion = 1;
	/// <summary>主栏组件服务版本。</summary>
	public const uint ServiceBarVersion = 1;
	/// <summary>设置项服务版本。</summary>
	public const uint ServiceSettingsVersion = 1;
	/// <summary>策略开关服务版本。</summary>
	public const uint ServicePolicyVersion = 1;

	/// <summary>主栏环境：桌面主栏，含放映时（INKEYS_BAR_ENVIRONMENT_DESKTOP）。</summary>
	public const uint BarEnvironmentDesktop = 1;
	/// <summary>主栏环境：白板主栏（INKEYS_BAR_ENVIRONMENT_WHITEBOARD）。</summary>
	public const uint BarEnvironmentWhiteboard = 2;

	/// <summary>功能点：开始批注，以及在批注工具之间切换（INKEYS_FEATURE_ANNOTATION_ENTER）。</summary>
	public const string FeatureAnnotationEnter = "annotation.enter";
	/// <summary>功能点前缀：后接主栏组件的完整 ID（INKEYS_FEATURE_BAR_BUTTON_PREFIX）。</summary>
	public const string FeatureBarButtonPrefix = "bar.button:";
}

/// <summary>宿主服务常用的 HRESULT（都是标准值，见 abi.h 的说明）。</summary>
public static class HResults
{
	/// <summary>成功。</summary>
	public const int S_OK = 0;
	/// <summary>成功，但没有做任何事（例如重复解除禁用）。</summary>
	public const int S_FALSE = 1;
	/// <summary>未指明的失败；也表示文件存在但读不了。</summary>
	public const int E_FAIL = unchecked((int)0x80004005);
	/// <summary>空指针。</summary>
	public const int E_POINTER = unchecked((int)0x80004003);
	/// <summary>宿主没有该服务或该版本；SDK 的封装在取不到服务时也用它表示“没有这项能力”。</summary>
	public const int E_NOINTERFACE = unchecked((int)0x80004002);
	/// <summary>参数不合法。</summary>
	public const int E_INVALIDARG = unchecked((int)0x80070057);
	/// <summary>内存不足。</summary>
	public const int E_OUTOFMEMORY = unchecked((int)0x8007000E);
	/// <summary>宿主已结束等待，服务不再可用。</summary>
	public const int E_ABORT = unchecked((int)0x80004004);
	/// <summary>HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)：找不到指定的文件（例如图标）。</summary>
	public const int FileNotFound = unchecked((int)0x80070002);
	/// <summary>HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS)：同名的东西已经存在。</summary>
	public const int AlreadyExists = unchecked((int)0x800700B7);
	/// <summary>HRESULT_FROM_WIN32(ERROR_NOT_FOUND)：找不到指定的条目或功能点。</summary>
	public const int NotFound = unchecked((int)0x80070490);
	/// <summary>HRESULT_FROM_WIN32(ERROR_DATATYPE_MISMATCH)：条目的类型与所调用的方法不符。</summary>
	public const int DatatypeMismatch = unchecked((int)0x8007065D);
	/// <summary>HRESULT_FROM_WIN32(ERROR_NOT_ENOUGH_QUOTA)：超过数量上限。</summary>
	public const int NotEnoughQuota = unchecked((int)0x80070718);
	/// <summary>HRESULT_FROM_WIN32(ERROR_INVALID_STATE)：插件已停止、句柄已失效，或在启动回调之前调用。</summary>
	public const int InvalidState = unchecked((int)0x8007139F);
}
