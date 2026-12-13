# 给 AI 编程助手的规则

本仓库是 Inkeys 插件 SDK。你在这里的工作通常是：基于 `templates\cpp\PluginTemplate` 或 `samples\cpp\Hello` 编写、修改一个 Inkeys 插件。下面的规则都是硬性要求；违反它们的后果通常是 Inkeys 进程崩溃或内存被写坏，而不是一条可以捕获的错误。

背景：插件 DLL 加载在 Inkeys 进程内，与宿主共享地址空间和进程堆，但**不共享** C++ 运行库、STL 实现与异常机制。宿主与插件之间唯一的约定是 `include\inkeys\plugin\abi.h`。

## 1. 接口纪律

- **不要修改 `include\inkeys\plugin\abi.h`。** 它是宿主与所有插件共用的二进制约定，改了就与宿主不兼容。需要新能力时向宿主提需求，不要自己加接口。
- **优先使用 `plugin.hpp` 的封装**：从 `inkeys::plugin::PluginBase` 派生，重写 `OnStartup` / `OnReady` / `OnShutdown`，文件末尾写一次 `INKEYS_PLUGIN_ENTRY(类名)`。不要手写两个导出函数。
- **异常不得越过边界。** `PluginBase` 的三个回调和 `Post` / `SetTimer` 传入的函数已经被封装接住；你自己实现的任何 `IInkeys*` 接口方法，必须在方法内部接住所有 C++ 异常并返回 `HRESULT`（可用 `inkeys::plugin::Guard`）。
- **字符串**：一律 UTF-16、以 0 结尾。
  - 宿主传进来的 `const wchar_t*` 只在本次调用期间有效，要留用必须自己复制。
  - 宿主返回的 `IInkeysString*` 归你所有，用完必须 `Release`（`TakeString` 会转成 `std::wstring` 并释放）。
  - 传给宿主的字符串必须以 0 结尾；`std::wstring_view` 不保证这一点，先转成 `std::wstring`。
- **谁分配谁释放。** 不要把 `new` / `malloc` 出来的内存交给宿主释放，也不要 `delete` / `free` 宿主给的指针。跨边界的对象一律走 `AddRef` / `Release`。
- **不要让 STL 类型出现在边界上**：`std::wstring`、`std::vector`、`std::function` 等只能在插件内部使用。
- **带 `size` 字段的结构体**：调用前把 `size` 填成 `sizeof`。
- **按“名称 + 版本”取服务**，取不到（`E_NOINTERFACE`，封装里表现为空指针）就降级，不要当成致命错误，也不要假设服务一定存在。
- 遇到不认识的阶段编号直接返回成功（`PluginBase` 已处理）。

## 2. 线程规则

- 插件的全部回调（`OnStartup`、`OnReady`、`OnShutdown`、`Post` 的任务、定时器回调）都在**该插件专属的工作线程**上依次执行，不会并发。回调之间共享的成员变量不需要加锁。
- **不要阻塞工作线程。** 回调要尽快返回；不要在回调里做网络请求、长时间的文件读写、`Sleep`、等待其他进程。
- 耗时工作放到插件自己创建的线程里，做完用 `Post` 把结果送回工作线程再处理。
- 宿主服务（日志、路径、任务、宿主信息）可以从插件的任意线程调用。
- 自己创建的线程：
  - 线程函数的最外层必须接住所有 C++ 异常；这里的崩溃宿主接不住，会让 Inkeys 崩溃。
  - 必须在 `OnShutdown` 里通知它停止并等它结束。
  - 不要在 `InkeysPluginCreate`（即插件类的构造函数）里创建线程，放到 `OnStartup`。
- 插件类的构造函数里不要做耗时工作，真正的初始化放到 `OnStartup`。

## 3. 退出回调的时限

- `OnShutdown(const ShutdownContext& context)` 必须在 `context.deadlineMs` 毫秒内返回。
- 超时后宿主不再等待，进程随即结束；此时还没写完的文件会留下半截数据。
- 所以：要保存的数据尽量平时就保存好；退出回调里只做收尾（停线程、写一次小文件）。

## 4. 清单与 ID

- 清单文件名固定为 `plugin.json`，放在工程目录下，UTF-8 编码。顶部用 `$schema` 引用 `schema\plugin.schema.json`。字段说明见 `docs\manifest.md`。
- 必填：`manifestVersion`（当前只能是 `1`）、`id`、`name`、`version`、`sdk`、`entry`。
- 版本号一律 `x.y.z` 三段数字。`sdk` 填构建所用的 SDK 版本，当前为 `0.1.0`。
- 插件 ID：点分、至少两段，每段只含字母、数字、`-`、`_`；**不得以 `Inkeys.` 开头**（不区分大小写）。
- `.vcxproj` 里的 `InkeysPluginId` 必须与 `plugin.json` 的 `id` 完全一致；插件目录名也必须等于 ID。
- `entry` 里的路径相对插件目录，不得跳出目录。架构子目录名固定：Win32 → `bin/x86/`，x64 → `bin/x64/`，ARM64 → `bin/arm64/`。DLL 文件名等于工程名，改了工程名要同步改这里。
- 插件自己的数据只写进数据目录（`DataDirectory()`，即插件目录下的 `Data\`），不要写到插件目录的其他位置，也不要写进 Inkeys 自己的目录。

## 5. 生成与调试

- 工程必须导入 `build\Inkeys.Plugin.props`（在 `Microsoft.Cpp.props` 之后）与 `build\Inkeys.Plugin.targets`（在 `Microsoft.Cpp.targets` 之后）。不要自己另配包含路径或复制脚本。
- 配置为 Debug、Release × Win32、x64、ARM64；工具集 v143，C++20，`/utf-8`。
- 命令行生成示例（MSBuild 的路径以本机 Visual Studio 的实际安装为准）：

  ```
  MSBuild.exe samples\cpp\Hello\Hello.sln /p:Configuration=Debug /p:Platform=x64
  ```

- 生成后的标准插件目录在 `<解决方案目录>\out\<配置>\<插件ID>\`。三种平台共用同一个目录。
- 调试：Inkeys.exe 的路径来自环境变量 `INKEYS_DEBUG_EXE`，或工程旁的 `Inkeys.Plugin.user.props` 里的 `InkeysDebugExe`（后者优先，且不进版本库）。启动参数是 `--plugin-dev-dir "<布局目录>"`，路径不带结尾反斜杠。前提是用户已在 Inkeys 设置的“插件”页打开插件模块总开关。
- 不要替用户启动 Inkeys 或修改用户的环境变量，除非用户明确要求。

## 6. 禁止事项

- 不调用 `abort`、`exit`、`_exit`、`quick_exit`、`std::terminate`、`ExitProcess`、`TerminateProcess`、`__fastfail`。插件无权结束 Inkeys 进程。（`samples\cpp\Hello` 里的 `__fastfail` 是验收用的故障开关，不是范例。）
- 不在 `DllMain` 里做任何事：不创建线程、不加载其他 DLL、不调用宿主。最好不写 `DllMain`。
- 不卸载自己：不调用 `FreeLibrary` / `FreeLibraryAndExitThread` 卸载插件 DLL。插件 DLL 一旦加载就驻留到进程结束。
- 不依赖宿主的运行库：不假设宿主与插件的 `malloc` / `free`、`FILE*`、`errno`、locale、STL 对象可以互通。
- 不安装进程级的全局钩子或处理器来改变宿主行为：`SetUnhandledExceptionFilter`、`_set_invalid_parameter_handler`、`signal`、`std::set_terminate`、`SetErrorMode` 等。
- 不修改宿主的窗口、窗口过程、线程优先级、进程优先级、当前目录、DLL 搜索路径。
- 不读写 Inkeys 的配置文件与其他插件的目录。
- 不把来自文件、网络、IPC 的数据当作可信数据：长度、范围、格式都要校验后再用。

## 7. 文件格式

- 所有文本文件用 CRLF 换行。
- `.h`、`.hpp`、`.cpp` 用 UTF-8 **带 BOM**。
- 其余文本文件（`.json`、`.md`、`.props`、`.targets`、`.vcxproj`、`.sln`）用 UTF-8 **不带 BOM**。
- 修改已有文件时保持它原来的编码与换行，不要造成整文件差异。
- 文档与注释用简体中文。

## 8. 修改本仓库时

- `abi.h` 的规则见 `docs\abi-rules.md`：已发布的接口只增不改。
- 改了 `build\` 下的共享属性或目标，要把模板与示例在 Win32、x64、ARM64 三种平台上各生成一遍确认。
- 新增清单字段时，`schema\plugin.schema.json` 与 `docs\manifest.md` 同步修改。
- 未经用户明确授权，不执行 `git commit`、`git push`。
