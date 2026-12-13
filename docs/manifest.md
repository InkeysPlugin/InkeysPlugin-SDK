# 清单 `plugin.json`

每个插件目录的根部都有一份 `plugin.json`。宿主在执行任何插件代码之前只读这份清单，就能决定：是否在插件页展示、是否兼容、是否加载。

- 编码 UTF-8，内容是一个 JSON 对象。
- 宿主不认识的字段一律忽略。
- 在编辑器里获得补全与校验：在顶部加一行 `$schema`，指向 SDK 的 `schema\plugin.schema.json`（相对路径即可）。

## 完整示例

```json
{
  "$schema": "../../../schema/plugin.schema.json",
  "manifestVersion": 1,
  "id": "example.rollcall",
  "name": "点名器",
  "description": "在主栏上放一个点名按钮。",
  "version": "1.2.0",
  "authors": [
    { "name": "某某", "email": "someone@example.com" }
  ],
  "url": "https://example.com/rollcall",
  "icon": "icon.png",
  "settings": "settings.json",
  "sdk": "0.2.0",
  "minHostVersion": "3.1.0",
  "entry": {
    "type": "native",
    "win32": "bin/x86/RollCall.dll",
    "x64": "bin/x64/RollCall.dll",
    "arm64": "bin/arm64/RollCall.dll"
  },
  "dependencies": [
    { "id": "example.lessons", "version": ">=1.0.0", "required": true }
  ],
  "capabilities": [],
  "contributes": {},
  "locales": {
    "en-US": { "name": "Roll Call", "description": "Adds a roll call button to the main bar." }
  }
}
```

## 字段

必填字段：`manifestVersion`、`id`、`name`、`version`、`sdk`、`entry`。

| 字段 | 类型 | 必填 | 说明 |
| --- | --- | --- | --- |
| `manifestVersion` | 整数 | 是 | 清单格式的版本，当前只有 `1`。高于宿主认识的版本时不加载。 |
| `id` | 字符串 | 是 | 插件 ID，见下文“插件 ID”。 |
| `name` | 字符串 | 是 | 显示名称（默认语言）。 |
| `description` | 字符串 | 否 | 简介（默认语言）。 |
| `version` | 字符串 | 是 | 插件自身的版本，`x.y.z`。 |
| `authors` | 数组 | 否 | 作者，1–8 项，见下文“作者”。 |
| `url` | 字符串 | 否 | 插件主页或源码仓库地址。 |
| `icon` | 字符串 | 否 | 图标文件，相对插件目录的路径。 |
| `settings` | 字符串 | 否 | 设置项声明文件，相对插件目录的路径，见下文“设置项”。 |
| `sdk` | 字符串 | 是 | 构建所用的 SDK（接口）版本，`x.y.z`。兼容规则见 [versioning.md](versioning.md)。 |
| `minHostVersion` | 字符串 | 否 | 要求的最低 Inkeys 版本，`x.y.z`。不写表示不限。 |
| `entry` | 对象 | 是 | 入口，见下文“入口”。 |
| `dependencies` | 数组 | 否 | 依赖的其他插件，见下文“依赖”。 |
| `capabilities` | 字符串数组 | 否 | 申请的能力名称。当前版本只在详情页列出，不解释内容。 |
| `contributes` | 对象 | 否 | 声明式贡献（主栏组件、设置项等）。保留字段，当前只要求是对象。 |
| `locales` | 对象 | 否 | 按语言给出的名称与简介，见下文“多语言”。 |

### 插件 ID

- 点分、至少两段，例如 `example.rollcall`。
- 每段只含字母、数字、`-`、`_`。
- 不得以 `Inkeys.` 开头（不区分大小写）；这个前缀留给宿主自己。
- 第一段不得是 `Component`（不区分大小写）：宿主内置主栏组件的 ID 以 `Component.` 开头，插件组件的完整 ID 是“插件 ID.本地 ID”，两者不能相撞。
- **插件目录名必须等于插件 ID。** 目录名不是合法 ID 的目录在扫描时被跳过。
- 建议用“作者或组织名.插件名”的形式，避免与别人的插件重名。
- 工程文件里的 `InkeysPluginId` 必须与它完全一致（区分大小写）；生成时会检查。

### 作者 `authors`

数组，1–8 项。每一项：

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `name` | 是 | 作者名，不能为空。 |
| `email` | 否 | 邮箱，不超过 254 个字符。 |

- 插件详情页显示各位作者的名字，多位作者之间用顿号隔开。
- 邮箱不在任何界面显示，用于把作者与其 GitHub 等账号对应起来；不想公开就不写。
- 写了 `authors` 就至少要有一项；不写这个字段也可以。早期草稿里的 `author`（单个字符串）已不再使用，宿主把它当作不认识的字段忽略。

### 设置项 `settings`

指向插件目录里的一份声明文件（通常就叫 `settings.json`），列出插件的设置项。宿主按它在插件详情页画出界面，并把取值保存到插件数据目录的 `Data\settings.json`；插件通过 `inkeys.settings` 服务读写取值、接收改动通知。

- 路径相对插件目录，规则与 `entry` 里的路径相同：不得是绝对路径，不得含 `..` 段，不得跳出插件目录。
- 声明文件是 UTF-8 JSON，不超过 256 KiB，结构见 `schema\settings.schema.json`（在声明文件顶部加一行 `$schema` 即可获得补全与校验）。最小的例子：

  ```json
  {
    "version": 1,
    "items": [
      { "type": "section", "title": "基本" },
      { "id": "enabled", "type": "toggle", "title": { "zh-CN": "启用", "en-US": "Enable" }, "default": true }
    ]
  }
  ```

- 条目类型共九种：`section`（分节标题）、`note`（说明文字）、`toggle`（开关）、`select`（下拉）、`slider`（滑块）、`integer`（整数输入）、`number`（数字输入）、`text`（文本输入）、`button`（按钮）。
- 文字（标题、说明、选项文字、按钮文字）可以写成字符串，也可以写成“语言标记 → 字符串”的对象来提供多种语言。
- 声明文件读不出或有任何一处不合法时，整份声明作废：插件照常加载，详情页显示一条说明，`inkeys.settings` 的读写都返回“找不到”。
- 插件没有加载时，用户同样可以在详情页查看和修改设置项；插件下次加载时读到新值。
- 用 SDK 的共享生成配置时，在工程里把声明文件列为 `None` 项并加上 `InkeysPluginContent=true`，生成后它会被复制进插件目录（见 `samples\cpp\Hello\Hello.vcxproj`）。

### 版本号

`version`、`sdk`、`minHostVersion` 都是 `x.y.z` 三段非负整数，不带前缀与后缀。`minHostVersion` 与宿主版本号的数字部分比较（宿主的版本串可能带后缀，如 `3.0.0-20261109a`，比较时只取 `3.0.0`）。

### 入口 `entry`

| 字段 | 说明 |
| --- | --- |
| `type` | `native`：原生 DLL。`dotnet`：托管程序集，保留给以后的 C# SDK；当前版本的宿主遇到它显示“此版本不支持”。`none`：没有代码、只有声明式内容，保留。 |
| `win32` | 32 位 x86 的 DLL 路径。 |
| `x64` | x64 的 DLL 路径。 |
| `arm64` | ARM64 的 DLL 路径。 |

- `type` 为 `native` 时，三个架构至少给出一个。
- 路径相对插件目录，建议用 `/` 分隔；不得是绝对路径，不得含 `..` 段，不得含 Windows 文件名禁用的字符，不得跳出插件目录。
- 当前 Inkeys 的架构在清单里没有对应项时，插件显示“架构不支持”，不加载。
- 宿主加载前会检查 DLL 文件头里的机器类型，与清单所在的架构项不符同样不加载。
- 用 SDK 的共享生成配置时，三个架构的产物分别在 `bin/x86/`、`bin/x64/`、`bin/arm64/`，文件名等于工程名。

### 依赖 `dependencies`

每一项：

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `id` | 是 | 被依赖插件的 ID。 |
| `version` | 否 | 最低版本要求，写作 `>=x.y.z` 或 `x.y.z`（两种写法含义相同）。不写表示任意版本。 |
| `required` | 否 | 是否必选，默认 `true`。 |

- 必选依赖缺失、未启用、自身不可加载或版本低于要求时，本插件不加载，插件页会说明是哪个依赖出了问题。
- 宿主按依赖顺序加载，被依赖者在前。可选依赖只影响顺序。
- 依赖成环时，环上的插件都不加载。

### 能力 `capabilities` 与贡献 `contributes`

这两个字段是为后续版本预留的位置。

- 能力名、功能点名、动作名共用一套点分命名：以 `inkeys.` 开头的由宿主定义，插件自定义的以插件 ID 开头。
- 当前版本的宿主只校验它们的类型，并在详情页原样列出 `capabilities`。

### 多语言 `locales`

键是语言标记（如 `en-US`、`zh-TW`），值是一个对象，可以给出该语言下的 `name` 与 `description`。界面语言在 `locales` 里没有对应项时，回落到顶层的 `name` 与 `description`。

## 插件目录

清单所在的目录就是插件目录，布局如下：

```
<插件ID>\
    plugin.json
    bin\<架构>\*.dll      程序文件
    Data\                 插件的数据目录；宿主更新与清理插件时不会动它
    .staged\              新版本文件的暂存处；下次启动、加载之前由宿主移入并删除
```

- 插件自己的数据（设置、缓存）只写进 `Data\`。运行时用 `DataDirectory()` 取它的路径。
- `.staged\`：已加载的 DLL 被系统锁住，插件无法在运行中覆盖自己。要自更新，就把新版本的文件按插件目录的结构放进 `.staged\`；下次启动时，宿主在加载任何插件之前把其中的内容整体覆盖到插件目录（`Data\` 除外）。替换失败则保留旧版本，并在插件页说明。

## 宿主不加载插件的几种情况

出现下列任一情况，宿主不加载该插件，并在插件页显示原因：

- 清单不是合法 JSON、缺必填字段、字段类型不对、ID 或版本号不合法。
- `manifestVersion` 高于宿主认识的版本。
- `minHostVersion` 高于当前 Inkeys 的版本。
- `sdk` 与宿主的接口版本不兼容。
- 当前架构没有对应的入口，或 DLL 的机器类型不符。
- 入口类型是 `dotnet`（当前版本不支持）。
- 必选依赖有问题。
- DLL 加载失败，或 DLL 报告的接口版本与宿主不兼容。
