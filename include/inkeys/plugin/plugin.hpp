// Inkeys 插件 SDK：C++ 便利封装（纯头文件）
//
// 在 abi.h 之上提供：智能指针、插件基类、回调入口的异常屏障、导出入口函数的宏，
// 以及主栏组件、设置项、策略开关三项服务的封装。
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
	// 主栏组件（inkeys.bar）
	// -----------------------------------------------------------------------
	// 一次点击的信息。
	struct BarClick
	{
		uint32_t environment = INKEYS_BAR_ENVIRONMENT_DESKTOP; // 取 INKEYS_BAR_ENVIRONMENT_*
		bool InWhiteboard() const noexcept { return environment == INKEYS_BAR_ENVIRONMENT_WHITEBOARD; }
	};

	// 用 std::function 实现的点击接收对象。宿主只在插件工作线程上调用它。
	class FunctionBarSink final : public Implements<IInkeysBarComponentSink>
	{
	public:
		FunctionBarSink(std::function<void(const BarClick&)> function, Logger logger)
			: function_(std::move(function)), logger_(std::move(logger)) {}
		HRESULT STDMETHODCALLTYPE OnClick(const InkeysBarClick* click) override
		{
			const HRESULT result = Guard([this, click]
			{
				BarClick info;
				if (click && click->size >= sizeof(InkeysBarClick)) info.environment = click->environment;
				if (function_) function_(info);
			});
			if (FAILED(result)) logger_.Error(L"主栏组件的点击回调抛出了未处理的异常");
			return result;
		}

	private:
		std::function<void(const BarClick&)> function_;
		Logger logger_;
	};

	// 已注册的主栏组件：可移动、不可复制，析构或 Remove() 即注销。各方法可在任意线程调用，
	// 改动在主栏的下一帧生效；句柄为空、插件已停止时返回 false。
	class BarComponent
	{
	public:
		BarComponent() noexcept = default;
		explicit BarComponent(Ref<IInkeysBarComponent> component) noexcept : component_(std::move(component)) {}
		BarComponent(const BarComponent&) = delete;
		BarComponent& operator=(const BarComponent&) = delete;
		BarComponent(BarComponent&&) noexcept = default;
		BarComponent& operator=(BarComponent&& other) noexcept
		{
			if (this != &other) { Remove(); component_ = std::move(other.component_); }
			return *this;
		}
		~BarComponent() { Remove(); }

		explicit operator bool() const noexcept { return static_cast<bool>(component_); }

		// 是否可点。禁用时按钮灰显且不产生点击。
		bool SetEnabled(bool enabled) const noexcept
		{
			return component_ && SUCCEEDED(component_->SetEnabled(enabled ? TRUE : FALSE));
		}
		// 是否显示为选中。禁用优先于选中。
		bool SetSelected(bool selected) const noexcept
		{
			return component_ && SUCCEEDED(component_->SetSelected(selected ? TRUE : FALSE));
		}
		// 改按钮下方的短文字。
		bool SetLabel(std::wstring_view label) const noexcept
		{
			if (!component_) return false;
			// 接口要求以 0 结尾；string_view 不保证，所以复制一份。
			try { const std::wstring text(label); return SUCCEEDED(component_->SetLabel(text.c_str())); }
			catch (...) { return false; }
		}
		// 恢复注册时的短文字。
		bool ResetLabel() const noexcept
		{
			return component_ && SUCCEEDED(component_->SetLabel(nullptr));
		}
		// 注销：按钮从主栏与组件库消失；用户布局里的位置保留，同一 ID 再次注册时回到原位。
		void Remove() noexcept
		{
			if (!component_) return;
			(void)component_->Remove();
			component_.Reset();
		}

	private:
		Ref<IInkeysBarComponent> component_;
	};

	// -----------------------------------------------------------------------
	// 策略开关（inkeys.policy）
	// -----------------------------------------------------------------------
	// 一次“禁用”的凭据：可移动、不可复制，析构或 Revoke() 即解除。
	class PolicyToken
	{
	public:
		PolicyToken() noexcept = default;
		explicit PolicyToken(Ref<IInkeysPolicyToken> token) noexcept : token_(std::move(token)) {}
		PolicyToken(const PolicyToken&) = delete;
		PolicyToken& operator=(const PolicyToken&) = delete;
		PolicyToken(PolicyToken&&) noexcept = default;
		PolicyToken& operator=(PolicyToken&& other) noexcept
		{
			if (this != &other) { Revoke(); token_ = std::move(other.token_); }
			return *this;
		}
		~PolicyToken() { Revoke(); }

		// 是否持有一次生效中的禁用。
		explicit operator bool() const noexcept { return static_cast<bool>(token_); }

		void Revoke() noexcept
		{
			if (!token_) return;
			(void)token_->Revoke();
			token_.Reset();
		}

	private:
		Ref<IInkeysPolicyToken> token_;
	};

	// -----------------------------------------------------------------------
	// 插件基类
	// -----------------------------------------------------------------------
	// 派生类按需重写 OnStartup / OnReady / OnShutdown。三者都在插件工作线程上执行；
	// 抛出的异常会被接住并记入日志，其中 OnStartup 抛异常视为插件初始化失败。
	// 主栏组件、设置项、策略开关三项服务是 0.2.0 加入的：宿主没有某项服务时，对应的方法安静地失败
	// （注册与禁用返回空句柄，读设置返回调用方给的默认值，写设置返回 false），不抛异常。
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
				// 以下三项取不到就保持为空，相关方法各自降级。
				(void)host_->QueryService(INKEYS_SERVICE_BAR, INKEYS_SERVICE_BAR_VERSION,
					__uuidof(IInkeysBar), reinterpret_cast<void**>(bar_.Put()));
				(void)host_->QueryService(INKEYS_SERVICE_SETTINGS, INKEYS_SERVICE_SETTINGS_VERSION,
					__uuidof(IInkeysSettings), reinterpret_cast<void**>(settings_.Put()));
				(void)host_->QueryService(INKEYS_SERVICE_POLICY, INKEYS_SERVICE_POLICY_VERSION,
					__uuidof(IInkeysPolicy), reinterpret_cast<void**>(policy_.Put()));
			});
		}

		HRESULT STDMETHODCALLTYPE OnStage(uint32_t stage) final
		{
			return Report(L"OnStage", Guard([this, stage]
			{
				if (stage == INKEYS_STAGE_STARTUP)
				{
					// 先订阅设置项事件，再进派生类的启动回调。
					SubscribeSettings();
					OnStartup();
				}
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
		// 用户在设置页改了某一项的值（插件自己写入不会触发）。事件是排队送达的，需要当前值时重新读取。
		virtual void OnSettingChanged(const std::wstring& /*itemId*/) {}
		// 用户点了设置页上的某个按钮项。
		virtual void OnSettingButton(const std::wstring& /*itemId*/) {}

		~PluginBase() override
		{
			// 接收对象可能比插件对象活得久（宿主还持有它的引用）：断开回指，之后到达的事件直接忽略。
			if (settingsSink_) settingsSink_->Detach();
		}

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

		// ---- 主栏组件 ----
		// 注册一个主栏组件，请在 OnStartup 或之后调用。
		//   localId      本地 ID：1–64 个字符，只含字母、数字、'-'、'_'；完整 ID 为“插件ID.本地ID”
		//   title        设置里组件库显示的名称，必填
		//   label        主栏按钮下方的短文字，可为空
		//   description  组件库里的说明，可为空
		//   iconPath     图标文件，相对插件目录，扩展名 .svg 或 .png
		//   onClick      点击处理，在插件工作线程上执行，不会阻塞主栏
		// 失败时返回空的 BarComponent（宿主没有这项能力、参数不合法、图标读不出、ID 重复、数量超限）；
		// 需要原因时传 error。注册成功后组件出现在组件库里，是否加入主栏由用户决定。
		BarComponent RegisterBarComponent(const std::wstring& localId, const std::wstring& title, const std::wstring& label,
			const std::wstring& description, const std::wstring& iconPath, std::function<void(const BarClick&)> onClick,
			HRESULT* error = nullptr) const noexcept
		{
			HRESULT result = E_NOINTERFACE;
			Ref<IInkeysBarComponent> component;
			if (bar_)
			{
				try
				{
					// 接收对象先由这里持有；宿主受理时自己再 AddRef，本函数返回时这里的引用随之放掉。
					const auto sink = Ref<IInkeysBarComponentSink>::Attach(new FunctionBarSink(std::move(onClick), logger_));
					InkeysBarComponentDesc desc{};
					desc.size = sizeof(desc);
					desc.localId = localId.c_str();
					desc.title = title.c_str();
					desc.label = label.empty() ? nullptr : label.c_str();
					desc.description = description.empty() ? nullptr : description.c_str();
					desc.iconPath = iconPath.c_str();
					result = bar_->RegisterComponent(&desc, sink.Get(), component.Put());
				}
				catch (const std::bad_alloc&) { result = E_OUTOFMEMORY; }
				catch (...) { result = E_FAIL; }
			}
			if (error) *error = result;
			return BarComponent(FAILED(result) ? Ref<IInkeysBarComponent>() : std::move(component));
		}

		// ---- 设置项 ----
		// 设置项由插件目录里的声明文件给出（清单的 settings 字段），宿主负责画界面与保存。
		// 读：取不到时（宿主没有这项能力、没有这一项、类型不符）返回 fallback。
		// 类型对应：toggle → Bool；integer → Int；slider、number → Number；select（选项的 value）、text → String。
		bool GetSettingBool(const std::wstring& itemId, bool fallback) const noexcept
		{
			BOOL value = FALSE;
			return settings_ && SUCCEEDED(settings_->GetBool(itemId.c_str(), &value)) ? value != FALSE : fallback;
		}
		int64_t GetSettingInt(const std::wstring& itemId, int64_t fallback) const noexcept
		{
			int64_t value = 0;
			return settings_ && SUCCEEDED(settings_->GetInt(itemId.c_str(), &value)) ? value : fallback;
		}
		double GetSettingNumber(const std::wstring& itemId, double fallback) const noexcept
		{
			double value = 0;
			return settings_ && SUCCEEDED(settings_->GetNumber(itemId.c_str(), &value)) ? value : fallback;
		}
		std::wstring GetSettingString(const std::wstring& itemId, const std::wstring& fallback) const
		{
			IInkeysString* value = nullptr;
			return settings_ && SUCCEEDED(settings_->GetString(itemId.c_str(), &value)) ? TakeString(value) : fallback;
		}
		// 写：成功返回 true。超出声明的范围、不是声明里的选项、宿主没有这项能力时返回 false。
		bool SetSettingBool(const std::wstring& itemId, bool value) const noexcept
		{
			return settings_ && SUCCEEDED(settings_->SetBool(itemId.c_str(), value ? TRUE : FALSE));
		}
		bool SetSettingInt(const std::wstring& itemId, int64_t value) const noexcept
		{
			return settings_ && SUCCEEDED(settings_->SetInt(itemId.c_str(), value));
		}
		bool SetSettingNumber(const std::wstring& itemId, double value) const noexcept
		{
			return settings_ && SUCCEEDED(settings_->SetNumber(itemId.c_str(), value));
		}
		bool SetSettingString(const std::wstring& itemId, const std::wstring& value) const noexcept
		{
			return settings_ && SUCCEEDED(settings_->SetString(itemId.c_str(), value.c_str()));
		}
		// 某一项在设置页上是否可操作。只影响界面，本次运行有效。
		bool SetSettingEnabled(const std::wstring& itemId, bool enabled) const noexcept
		{
			return settings_ && SUCCEEDED(settings_->SetItemEnabled(itemId.c_str(), enabled ? TRUE : FALSE));
		}
		// 改某一项的说明文字（例如显示“已连接”），本次运行有效。
		bool SetSettingDescription(const std::wstring& itemId, const std::wstring& description) const noexcept
		{
			return settings_ && SUCCEEDED(settings_->SetItemDescription(itemId.c_str(), description.c_str()));
		}
		// 恢复声明里的说明文字。
		bool ResetSettingDescription(const std::wstring& itemId) const noexcept
		{
			return settings_ && SUCCEEDED(settings_->SetItemDescription(itemId.c_str(), nullptr));
		}

		// ---- 策略开关 ----
		// 禁用一个功能点：featureId 取 INKEYS_FEATURE_*，reason 是给用户看的一句原因（必填）。
		// 返回的凭据析构或 Revoke() 即解除；多个插件可以同时禁用同一个功能点，全部解除后才恢复。
		// 失败时返回空凭据（宿主没有这项能力、不认识的功能点）；需要原因时传 error。
		PolicyToken DenyFeature(const std::wstring& featureId, const std::wstring& reason, HRESULT* error = nullptr) const noexcept
		{
			HRESULT result = E_NOINTERFACE;
			Ref<IInkeysPolicyToken> token;
			if (policy_) result = policy_->Deny(featureId.c_str(), reason.c_str(), token.Put());
			if (error) *error = result;
			return PolicyToken(FAILED(result) ? Ref<IInkeysPolicyToken>() : std::move(token));
		}
		// 禁用一个主栏按钮，componentId 是组件的完整 ID（内置按钮或插件组件都可以）。
		PolicyToken DenyBarButton(const std::wstring& componentId, const std::wstring& reason, HRESULT* error = nullptr) const noexcept
		{
			try { return DenyFeature(std::wstring(INKEYS_FEATURE_BAR_BUTTON_PREFIX) + componentId, reason, error); }
			catch (...)
			{
				if (error) *error = E_OUTOFMEMORY;
				return PolicyToken();
			}
		}

	private:
		// 设置项事件的接收对象：把宿主的通知转给上面两个虚函数。
		class SettingsSink final : public Implements<IInkeysSettingsSink>
		{
		public:
			explicit SettingsSink(PluginBase* owner) noexcept : owner_(owner) {}
			void Detach() noexcept { owner_ = nullptr; }
			HRESULT STDMETHODCALLTYPE OnChanged(const wchar_t* itemId) override
			{
				return Dispatch(L"OnSettingChanged", itemId, &PluginBase::OnSettingChanged);
			}
			HRESULT STDMETHODCALLTYPE OnButton(const wchar_t* itemId) override
			{
				return Dispatch(L"OnSettingButton", itemId, &PluginBase::OnSettingButton);
			}

		private:
			HRESULT Dispatch(const wchar_t* where, const wchar_t* itemId, void (PluginBase::*handler)(const std::wstring&)) noexcept
			{
				PluginBase* const owner = owner_;
				if (!owner || !itemId) return S_OK;
				return owner->Report(where, Guard([&] { (owner->*handler)(std::wstring(itemId)); }));
			}

			PluginBase* owner_;
		};

		void SubscribeSettings()
		{
			if (!settings_ || settingsSink_) return;
			settingsSink_ = Ref<SettingsSink>::Attach(new SettingsSink(this));
			if (FAILED(settings_->Subscribe(settingsSink_.Get()))) settingsSink_.Reset();
		}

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
		Ref<IInkeysBar> bar_;
		Ref<IInkeysSettings> settings_;
		Ref<IInkeysPolicy> policy_;
		Ref<SettingsSink> settingsSink_;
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
