# Inkeys 插件 SDK

用来给 [Inkeys（智绘教）](https://github.com/Alan-CRL/Inkeys) 编写插件的开发包。当前提供 C++ 部分：一份二进制接口头文件、一层纯头文件的 C++ 封装、空白模板工程、示例插件、清单的 JSON Schema，以及 Visual Studio 里一键调试所需的共享生成配置。

> **接口版本 0.x，尚未冻结。** 当前 SDK 版本为 `0.1.0`。主版本为 0 期间接口可能调整，插件必须用与宿主完全相同的次版本构建；接口冻结之后才保证向后兼容。详见 [docs/versioning.md](docs/versioning.md)。

## 插件是什么

- 一个插件就是一个目录：一份清单 `plugin.json`，加上各架构的 DLL。
- 插件 DLL 加载进 Inkeys 进程，在宿主为它单独准备的工作线程上运行，通过 COM 风格的接口向宿主要服务（日志、路径、任务与定时器、宿主信息）。
- 插件拥有与 Inkeys 相同的全部权限，所以用户必须先在 Inkeys 设置的“插件”页打开插件模块总开关、再单独启用某个插件，它才会被加载。

## 目录结构

```
include\inkeys\plugin\abi.h        二进制接口（宿主与插件的唯一约定，不要修改）
include\inkeys\plugin\plugin.hpp   C++ 封装：插件基类、智能指针、异常屏障、入口宏
schema\plugin.schema.json          清单 plugin.json 的 JSON Schema
build\Inkeys.Plugin.props          共享生成属性：包含路径、输出目录、一键调试预设
build\Inkeys.Plugin.targets        共享生成目标：生成前检查清单，生成后摆成标准插件目录
templates\cpp\PluginTemplate\      空白插件工程，复制即用
samples\cpp\Hello\                 示例插件，覆盖全部回调与服务
docs\                              详细文档
AGENTS.md                          给 AI 编程助手看的规则
```

## 环境要求

- Visual Studio 2022 或更新版本，装有“使用 C++ 的桌面开发”与 v143 工具集。
- 要生成哪种架构，就要装对应架构的生成工具（x86/x64、ARM64）。
- 一份可运行的 Inkeys（带插件模块的版本），用于调试。

## 三步起一个插件

1. **复制模板**：把 `templates\cpp\PluginTemplate` 整个目录复制到你想放的位置。
2. **改两处标识**：
   - `plugin.json`：`id`、`name`、`description`、`version`、`authors`。
   - `PluginTemplate.vcxproj`：`InkeysPluginId`，必须与 `plugin.json` 的 `id` 完全一致（区分大小写）。
   - 如果复制到了 SDK 仓库之外：把 `.vcxproj` 里的 `InkeysPluginSdkPath` 改成 SDK 根目录的路径（带结尾反斜杠），并把 `plugin.json` 顶部 `$schema` 的路径改成指向 SDK 的 `schema\plugin.schema.json`。
3. **生成**：打开 `.sln`，选好配置与平台，生成。

插件 ID 的规则：点分、至少两段，每段只含字母、数字、`-`、`_`；不得以 `Inkeys.` 开头（不区分大小写）。例如 `example.rollcall`。

如果给工程改了名字，DLL 的文件名会跟着工程名变，记得同步修改 `plugin.json` 里 `entry` 的三个路径，以及 `.sln` 里对工程文件的引用。

源码里写法最少是这样（模板已经写好）：

```cpp
#include <inkeys/plugin/plugin.hpp>

class MyPlugin final : public inkeys::plugin::PluginBase
{
    void OnStartup() override { Log().Info(L"你好"); }
};

INKEYS_PLUGIN_ENTRY(MyPlugin)
```

## 生成后的布局目录

生成之后，共享目标会把产物摆成一个标准插件目录（下称“布局目录”）：

```
<解决方案目录>\out\<配置>\<插件ID>\
    plugin.json
    icon.png              （工程目录下有才复制）
    bin\x86\*.dll         Win32 平台的产物
    bin\x64\*.dll         x64 平台的产物
    bin\arm64\*.dll       ARM64 平台的产物
    Data\                 插件的数据目录
```

三种平台共用同一个布局目录：把三种平台都生成一遍，它就是一个完整的多架构插件目录。只生成一种平台也可以，只是这个插件在其他架构的 Inkeys 上会显示“架构不支持”。

生成前会检查：工程是否定义了 `InkeysPluginId`、它是否合法、`plugin.json` 是否存在、其中的 `id` 是否与 `InkeysPluginId` 一致。不通过就报错。

## 一键调试

共享属性已经把调试命令设成“启动 Inkeys，并让它从布局目录加载本插件”，等价于：

```
Inkeys.exe --plugin-dev-dir "<布局目录>"
```

你只需要做两件事：

1. **告诉它 Inkeys.exe 在哪**，两种方式任选其一：
   - 设置环境变量 `INKEYS_DEBUG_EXE` 为 Inkeys.exe 的完整路径，然后重新打开 Visual Studio（环境变量在启动时读取）。
   - 在工程旁新建 `Inkeys.Plugin.user.props`（已在 `.gitignore` 里，不进版本库），它优先于环境变量：

     ```xml
     <Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
       <PropertyGroup>
         <InkeysDebugExe>D:\Path\To\Inkeys.exe</InkeysDebugExe>
       </PropertyGroup>
     </Project>
     ```

2. **在 Inkeys 设置的“插件”页打开插件模块总开关**（只需一次）。总开关代表你对风险的知情同意，没打开时开发加载参数不生效。

之后在 Visual Studio 里选一个与 Inkeys.exe 架构相同的平台，按 F5：Inkeys 启动并加载你的插件，断点可用，插件写的日志同时出现在输出窗口。

以开发方式加载的插件有几点不同：

- 不要求它在已启用的插件列表里。
- 出故障时不会被自动禁用。
- 检测到调试器附加时，宿主不对启动与退出回调计时，所以可以在断点处随意停留。

注意事项：

- 平台要与 Inkeys.exe 的架构一致，否则布局目录里没有对应架构的 DLL。
- 按 F5 之前先退出已经在运行的 Inkeys：默认情况下 Inkeys 只允许一个实例，后启动的会直接退出。
- 带 `--plugin-dev-dir` 启动时，Inkeys 本次不会做“超级置顶”的重新拉起（否则调试器跟不到新进程），所以调试期间插件窗口之外的置顶效果与平时不同，属于正常现象。
- 想临时不加载任何插件，可以带 `--plugin-safe-mode` 启动 Inkeys。
- Inkeys 运行期间插件 DLL 被系统锁住，这时重新生成会在复制到布局目录这一步失败。先退出 Inkeys 再生成。

## 手工安装

把布局目录**整个**复制到 Inkeys 程序目录的 `Inkeys\Plugin\` 下，目录名保持等于插件 ID：

```
<Inkeys.exe 所在目录>\Inkeys\Plugin\<插件ID>\plugin.json
<Inkeys.exe 所在目录>\Inkeys\Plugin\<插件ID>\bin\...
```

然后在 Inkeys 设置的“插件”页打开总开关、启用这个插件，重启 Inkeys 后生效。新放进去的插件一律默认关闭。

发给别人用时请用 Release 配置。运行库的选择与宿主无关，但要保证对方机器上能加载：模板默认静态链接运行库（`/MT`），不要求对方装有 VC 运行库；改成动态运行库（`/MD`）时，要自己保证对方装有对应的 VC 运行库。Debug 配置的动态运行库（`/MDd`）只在装有 Visual Studio 的机器上才有。

## 版本规则摘要

- 版本号一律 `x.y.z` 三段数字：插件版本 `version`、所用 SDK 版本 `sdk`、最低宿主版本 `minHostVersion`。
- 接口兼容判断：主版本必须相等；插件的次版本不得高于宿主的次版本；修订号不参与判断。**主版本为 0 期间，次版本也必须完全相等。**
- 宿主在两处核对：先看清单里的 `sdk`，加载 DLL 之后再向 DLL 问一次它构建时所用的接口版本。任何一处不兼容都不会调用插件的业务代码。
- `minHostVersion` 高于当前 Inkeys 版本时不加载，并在插件页说明原因。

## 许可

本 SDK 以 MIT 许可证发布，见 [LICENSE](LICENSE)。

- 只引用本 SDK 的插件，可以自行选择许可证，包括闭源发布。
- 我们推荐以 GPLv3 兼容的许可证发布插件，以鼓励开源。
- 引用了 Inkeys 主仓库代码的插件，必须按主仓库的许可证（GPL-3.0）开源。

## 文档

- [docs/manifest.md](docs/manifest.md)：清单 `plugin.json` 逐字段说明。
- [docs/lifecycle-and-threading.md](docs/lifecycle-and-threading.md)：生命周期三个阶段、工作线程、任务与定时器、退出时限。
- [docs/abi-rules.md](docs/abi-rules.md)：二进制接口的规则。
- [docs/versioning.md](docs/versioning.md)：版本号与兼容判断。
- [docs/safety.md](docs/safety.md)：对插件作者的安全要求。**发布插件之前请务必读完。**
- [AGENTS.md](AGENTS.md)：给 AI 编程助手看的规则。
