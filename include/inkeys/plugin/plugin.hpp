// Inkeys 插件 SDK：C++ 便利封装（纯头文件）
//
// 在 abi.h 之上提供：智能指针、插件基类、回调入口的异常屏障、导出入口函数的宏。
// 这里可以随意使用 C++ 标准库——它们只存在于插件自己的 DLL 里，不会越过二进制边界。
//
// 最小用法：
//
//   class MyPlugin final : public inkeys::plugin::PluginBase
//   {
//       void OnStartup() override { Log().Info(L"你好"); }
//   };
//   INKEYS_PLUGIN_ENTRY(MyPlugin)
#pragma once

#include "abi.h"

#include <atomic>
#include <exception>
#include <functional>
#include <new>
#include <string>
#include <string_view>
#include <utility>

namespace inkeys::plugin
{
	// -----------------------------------------------------------------------
	// 接口指针：负责 AddRef / Release
	// -----------------------------------------------------------------------
	template <typename T>
	class Ref
	{
	public:
		Ref() noexcept = default;
		Ref(std::nullptr_t) noexcept {}
		// 接管一个已经 AddRef 过的指针。
		static Ref Attach(T* pointer) noexcept { Ref result; result.pointer_ = pointer; return result; }
		explicit Ref(T* pointer) noexcept : pointer_(pointer) { if (pointer_) pointer_->AddRef(); }
		Ref(const Ref& other) noexcept : pointer_(other.pointer_) { if (pointer_) pointer_->AddRef(); }
		Ref(Ref&& other) noexcept : pointer_(std::exchange(other.pointer_, nullptr)) {}
		~Ref() { Reset(); }

		Ref& operator=(const Ref& other) noexcept
		{
			if (this != &other) { Ref copy(other); std::swap(pointer_, copy.pointer_); }
			return *this;
		}
		Ref& operator=(Ref&& other) noexcept
		{
			if (this != &other) { Reset(); pointer_ = std::exchange(other.pointer_, nullptr); }
			return *this;
		}

		void Reset() noexcept { if (auto* old = std::exchange(pointer_, nullptr)) old->Release(); }
		T* Get() const noexcept { return pointer_; }
		T* operator->() const noexcept { return pointer_; }
		explicit operator bool() const noexcept { return pointer_ != nullptr; }
		// 用作输出参数：先释放当前持有的指针，再把地址交出去。
		T** Put() noexcept { Reset(); return &pointer_; }
		// 交出所有权，不 Release。
		T* Detach() noexcept { return std::exchange(pointer_, nullptr); }

	private:
		T* pointer_ = nullptr;
	};

	// 把宿主返回的 IInkeysString 转成 std::wstring 并释放它。
	inline std::wstring TakeString(IInkeysString* value)
	{
		if (!value) return {};
		// 先接管，再复制：复制时即使内存不足抛出异常，宿主的字符串对象也会被释放。
		const Ref<IInkeysString> holder = Ref<IInkeysString>::Attach(value);
		return std::wstring(holder->Data(), holder->Length());
	}

	// -----------------------------------------------------------------------
	// 引用计数与 QueryInterface 的通用实现
	// -----------------------------------------------------------------------
	template <typename Interface>
	class Implements : public Interface
	{
	public:
		HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override
		{
			if (!object) return E_POINTER;
			if (IsEqualIID(iid, __uuidof(IUnknown)) || IsEqualIID(iid, __uuidof(Interface)))
			{
				*object = static_cast<Interface*>(this);
				this->AddRef();
				return S_OK;
			}
			*object = nullptr;
			return E_NOINTERFACE;
		}
		ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
		ULONG STDMETHODCALLTYPE Release() override
		{
			const ULONG remaining = --references_;
			if (remaining == 0) delete this;
			return remaining;
		}

	protected:
		Implements() = default;
		virtual ~Implements() = default;

	private:
		std::atomic<ULONG> references_{ 1 };
	};

	// 异常屏障：把函数体里抛出的任何 C++ 异常变成失败的 HRESULT。
	template <typename Function>
	HRESULT Guard(Function&& function) noexcept
	{
		try { function(); return S_OK; }
		catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
		catch (...) { return E_FAIL; }
	}

	// 用 std::function 实现的回调对象。
	class FunctionCallback final : public Implements<IInkeysCallback>
	{
	public:
		explicit FunctionCallback(std::function<void()> function) : function_(std::move(function)) {}
		HRESULT STDMETHODCALLTYPE Invoke() override
		{
			return Guard([this] { if (function_) function_(); });
		}

	private:
		std::function<void()> function_;
	};

	// -----------------------------------------------------------------------
	// 宿主服务的薄封装
	// -----------------------------------------------------------------------
	class Logger
	{
	public:
		Logger() = default;
		explicit Logger(Ref<IInkeysLog> log) : log_(std::move(log)) {}
		void Write(uint32_t level, std::wstring_view message) const noexcept
		{
			if (!log_) return;
			// 接口要求以 0 结尾；string_view 不保证，所以复制一份。
			try { const std::wstring text(message); log_->Write(level, text.c_str()); }
			catch (...) {}
		}
		void Debug(std::wstring_view message) const noexcept { Write(INKEYS_LOG_DEBUG, message); }
		void Info(std::wstring_view message) const noexcept { Write(INKEYS_LOG_INFO, message); }
		void Warn(std::wstring_view message) const noexcept { Write(INKEYS_LOG_WARN, message); }
		void Error(std::wstring_view message) const noexcept { Write(INKEYS_LOG_ERROR, message); }

	private:
		Ref<IInkeysLog> log_;
	};

	struct HostVersion
	{
		uint32_t major = 0;
		uint32_t minor = 0;
		uint32_t patch = 0;
	};

	// -----------------------------------------------------------------------
	// 插件基类
	// -----------------------------------------------------------------------
	// 派生类按需重写 OnStartup / OnReady / OnShutdown。三者都在插件工作线程上执行；
	// 抛出的异常会被接住并记入日志，其中 OnStartup 抛异常视为插件初始化失败。
	class PluginBase : public Implements<IInkeysPlugin>
	{
	public:
		// 由入口函数调用，派生类不需要关心。
		HRESULT Attach(IInkeysHost* host) noexcept
		{
			if (!host) return E_POINTER;
			host_ = Ref<IInkeysHost>(host);
			return Guard([this]
			{
				Ref<IInkeysLog> log;
				if (SUCCEEDED(host_->QueryService(INKEYS_SERVICE_LOG, INKEYS_SERVICE_LOG_VERSION,
					__uuidof(IInkeysLog), reinterpret_cast<void**>(log.Put()))))
					logger_ = Logger(std::move(log));
				(void)host_->QueryService(INKEYS_SERVICE_PATHS, INKEYS_SERVICE_PATHS_VERSION,
					__uuidof(IInkeysPaths), reinterpret_cast<void**>(paths_.Put()));
				(void)host_->QueryService(INKEYS_SERVICE_TASKS, INKEYS_SERVICE_TASKS_VERSION,
					__uuidof(IInkeysTasks), reinterpret_cast<void**>(tasks_.Put()));
				(void)host_->QueryService(INKEYS_SERVICE_HOST_INFO, INKEYS_SERVICE_HOST_INFO_VERSION,
					__uuidof(IInkeysHostInfo), reinterpret_cast<void**>(hostInfo_.Put()));
			});
		}

		HRESULT STDMETHODCALLTYPE OnStage(uint32_t stage) final
		{
			return Report(L"OnStage", Guard([this, stage]
			{
				if (stage == INKEYS_STAGE_STARTUP) OnStartup();
				else if (stage == INKEYS_STAGE_READY) OnReady();
				// 不认识的阶段直接忽略，保证在更新的宿主上仍能工作。
			}));
		}

		HRESULT STDMETHODCALLTYPE OnShutdown(uint32_t deadlineMs) final
		{
			return Report(L"OnShutdown", Guard([this, deadlineMs] { OnShutdown(ShutdownContext{ deadlineMs }); }));
		}

	protected:
		struct ShutdownContext
		{
			uint32_t deadlineMs = 0; // 留给本次回调的毫秒数
		};

		// 启动：宿主的日志、配置、多语言已就绪。在这里做初始化。
		virtual void OnStartup() {}
		// 就绪：宿主启动完成。
		virtual void OnReady() {}
		// 退出：保存数据、停掉自己的线程。必须在 deadlineMs 内返回。
		virtual void OnShutdown(const ShutdownContext&) {}

		// ---- 宿主能力 ----
		IInkeysHost* Host() const noexcept { return host_.Get(); }
		const Logger& Log() const noexcept { return logger_; }

		// 取任意宿主服务；宿主没有时返回空指针。
		template <typename Service>
		Ref<Service> QueryService(const wchar_t* name, uint32_t version) const noexcept
		{
			Ref<Service> service;
			if (host_) (void)host_->QueryService(name, version, __uuidof(Service),
				reinterpret_cast<void**>(service.Put()));
			return service;
		}

		std::wstring PluginId() const
		{
			IInkeysString* value = nullptr;
			return host_ && SUCCEEDED(host_->GetPluginId(&value)) ? TakeString(value) : std::wstring();
		}
		std::wstring PluginDirectory() const
		{
			IInkeysString* value = nullptr;
			return paths_ && SUCCEEDED(paths_->GetPluginDirectory(&value)) ? TakeString(value) : std::wstring();
		}
		std::wstring DataDirectory() const
		{
			IInkeysString* value = nullptr;
			return paths_ && SUCCEEDED(paths_->GetDataDirectory(&value)) ? TakeString(value) : std::wstring();
		}
		HostVersion GetHostVersion() const noexcept
		{
			HostVersion version;
			if (hostInfo_) (void)hostInfo_->GetHostVersion(&version.major, &version.minor, &version.patch);
			return version;
		}
		std::wstring Language() const
		{
			IInkeysString* value = nullptr;
			return hostInfo_ && SUCCEEDED(hostInfo_->GetLanguage(&value)) ? TakeString(value) : std::wstring();
		}

		// 把函数投递到插件工作线程执行。可从任意线程调用。
		bool Post(std::function<void()> function) const
		{
			if (!tasks_) return false;
			auto callback = Ref<IInkeysCallback>::Attach(new FunctionCallback(std::move(function)));
			return SUCCEEDED(tasks_->Post(callback.Get()));
		}
		// 创建定时器，返回定时器编号；失败返回 0。回调在插件工作线程上执行。
		uint64_t SetTimer(uint32_t intervalMs, bool repeat, std::function<void()> function) const
		{
			if (!tasks_) return 0;
			auto callback = Ref<IInkeysCallback>::Attach(new FunctionCallback(std::move(function)));
			uint64_t timerId = 0;
			return SUCCEEDED(tasks_->SetTimer(intervalMs, repeat ? INKEYS_TIMER_REPEAT : INKEYS_TIMER_ONCE,
				callback.Get(), &timerId)) ? timerId : 0;
		}
		void CancelTimer(uint64_t timerId) const noexcept
		{
			if (tasks_ && timerId != 0) (void)tasks_->CancelTimer(timerId);
		}

	private:
		HRESULT Report(const wchar_t* where, HRESULT result) const noexcept
		{
			if (FAILED(result))
			{
				try { logger_.Error(std::wstring(where) + L" 抛出了未处理的异常"); }
				catch (...) {}
			}
			return result;
		}

		Ref<IInkeysHost> host_;
		Ref<IInkeysPaths> paths_;
		Ref<IInkeysTasks> tasks_;
		Ref<IInkeysHostInfo> hostInfo_;
		Logger logger_;
	};

	// 入口函数的实现体，供 INKEYS_PLUGIN_ENTRY 使用。
	template <typename Plugin>
	HRESULT CreatePlugin(IInkeysHost* host, IInkeysPlugin** plugin) noexcept
	{
		if (!plugin) return E_POINTER;
		*plugin = nullptr;
		Plugin* instance = nullptr;
		const HRESULT created = Guard([&] { instance = new Plugin(); });
		if (FAILED(created)) return created;
		const HRESULT attached = instance->Attach(host);
		if (FAILED(attached)) { instance->Release(); return attached; }
		*plugin = instance;
		return S_OK;
	}
}

// 生成插件 DLL 的两个导出函数。每个插件 DLL 在某一个 .cpp 里写一次。
// 用 /EXPORT 指令给出不带修饰的导出名：x86 下 __cdecl 的符号带下划线前缀，其余架构不带。
#if defined(_M_IX86)
#define INKEYS_PLUGIN_EXPORT_PRAGMA(name) __pragma(comment(linker, "/EXPORT:" name "=_" name))
#else
#define INKEYS_PLUGIN_EXPORT_PRAGMA(name) __pragma(comment(linker, "/EXPORT:" name))
#endif

#define INKEYS_PLUGIN_ENTRY(PluginClass)                                                        \
	extern "C" void __cdecl InkeysPluginGetAbiVersion(InkeysPluginAbiVersion* version)          \
	{                                                                                           \
		if (!version || version->size < sizeof(InkeysPluginAbiVersion)) return;                 \
		version->major = INKEYS_PLUGIN_ABI_MAJOR;                                               \
		version->minor = INKEYS_PLUGIN_ABI_MINOR;                                               \
		version->patch = INKEYS_PLUGIN_ABI_PATCH;                                               \
		version->reserved = 0;                                                                  \
	}                                                                                           \
	extern "C" HRESULT __cdecl InkeysPluginCreate(IInkeysHost* host, IInkeysPlugin** plugin)    \
	{                                                                                           \
		return ::inkeys::plugin::CreatePlugin<PluginClass>(host, plugin);                       \
	}                                                                                           \
	INKEYS_PLUGIN_EXPORT_PRAGMA("InkeysPluginGetAbiVersion")                                    \
	INKEYS_PLUGIN_EXPORT_PRAGMA("InkeysPluginCreate")
