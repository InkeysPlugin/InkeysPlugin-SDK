# Inkeys 插件 SDK

用来给 [Inkeys](https://github.com/Alan-CRL/Inkeys) 编写插件的开发包。提供 C++ 与 C#（.NET 10）两部分，接口版本 `0.2.0`（主版本为 0 期间尚未冻结，插件必须用与 Inkeys 相同的次版本构建）。

## 目录

```
include\inkeys\plugin\   二进制接口 abi.h（Inkeys 与插件之间唯一的约定，不要修改）与 C++ 封装 plugin.hpp
build\                   共享的 MSBuild 属性与目标：包含路径、输出目录、生成前检查、摆放插件目录、一键调试
schema\                  清单 plugin.json 与设置声明 settings.json 的 JSON Schema
samples\cpp\Hello\       示例插件，覆盖全部回调与宿主服务
samples\csharp\Hello\    C# 版示例插件，与 C++ 版逐项对等
templates\cpp\PluginTemplate\   空白插件工程，复制即用
dotnet\                  C# 部分：src\Inkeys.Plugin\（NuGet 包 Inkeys.Plugin：接口声明、封装与生成目标）、
                         templates\Inkeys.Plugin.Templates\（dotnet new inkeys-plugin 模板包）
```

C# 部分的包只在本机生成，不发布到 nuget.org。在 `dotnet\` 目录下：

```
dotnet pack src\Inkeys.Plugin -c Release                      运行时库，输出到 artifacts\packages\
dotnet pack templates\Inkeys.Plugin.Templates -c Release      模板包，同上
dotnet new install artifacts\packages\Inkeys.Plugin.Templates.0.2.0.nupkg
dotnet new inkeys-plugin -n MyPlugin --id example.myplugin --sdk <本仓库的位置>
```

## 文档

使用说明在 Inkeys 官网：<https://www.inkeys.top/plugin/>

- 快速开始：<https://www.inkeys.top/plugin/quick-start>
- 给 AI 编程助手：<https://www.inkeys.top/plugin/ai>

## 许可

本 SDK 以 MIT 许可证发布，见 [LICENSE](LICENSE)。只引用本 SDK 的插件可以自行选择许可证；引用了 Inkeys 主仓库代码的插件，必须按主仓库的许可证（GPL-3.0）开源。
