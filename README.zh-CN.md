<p align="center">
  <img src="docs/assets/shan-hai.png" alt="山&amp;海" width="720">
</p>

<p align="center">
  <a href="https://github.com/troveminecraft/ShanHai/releases/tag/v0.4.0"><img src="https://img.shields.io/badge/release-0.4.0-2ea44f" alt="0.4.0"></a>
  <img src="https://img.shields.io/badge/Minecraft_Bedrock-1.26.51.01-62b47a" alt="Minecraft Bedrock 1.26.51.01">
  <img src="https://img.shields.io/badge/LeviLamina-26.51.9-00a896" alt="LeviLamina 26.51.9">
  <img src="https://img.shields.io/badge/Windows-x64-0078d4" alt="Windows x64">
</p>

<p align="center">
  <a href="https://github.com/troveminecraft/ShanHai/releases/tag/v0.4.0">下载安装</a> ·
  <a href="docs/BUILDING.md">从源码构建</a> ·
  <a href="https://github.com/troveminecraft/ShanHai/issues">反馈问题</a>
</p>

# 山&海 · mountains&seas

**[0.4.24 预发布](https://github.com/troveminecraft/ShanHai/releases/tag/v0.4.24-rc.1)** 仅适用于 Windows 1.26.60.05 和 LeviLamina 26.60.6。启动器索引更新后可选择预发布版，也可以直接导入对应 ZIP。安装后显示 0.4.24。升级前请备份存档，打开山海世界时请保持模组启用。

创建世界优先检查附近的出生点。加载时使用主菜单环绕全景。新规划村庄中，花坛旁的平地门口更贴合道路。部分场景仍可能出现缺块，存档检查工具只报告疑似缺块，不会自动重建方块。

26.51 和 26.20 继续使用 0.4.0。新的红树林规则限定在温暖、湿润的内陆盆地，连片主要跨度至少 160 格，树木加密且根部落在浅水中的泥地上。`/locate biome` 在山海存档中后台检索冻结配方，普通存档保留原版行为。

[English](README.md) · 简体中文

翻过山脊，沿着河流往下走，看看下一片森林和海岸是什么样子。

**山&海**是 Minecraft 基岩版的主世界生成模组，运行于 Windows 客户端的 LeviLamina。山地、水系、森林和地下洞穴共同构成新的地貌，原版结构也会参与生成。

## 在这里可以遇见什么

- 山脉、峡谷与火山，以及连接山地、平原和海岸的河流、湖泊。
- 森林、湿地、沙漠和冰川；超级冰川中还有冰锥与深裂谷。
- 曲折的地下通道、洞室，以及地下水和深层岩浆区域。
- 村庄、沉船、神殿、古城等原版结构，按地形规则选择位置。

种子可以自行填写。创建世界时先准备附近区域，之后随探索继续生成，不设固定的测试地图边界。

## 安装

| Minecraft for Windows | LeviLamina 客户端 | 安装包 |
|---|---|---|
| 1.26.60.05 | 26.60.6 | [`mountains-and-seas-0.4.24-Windows-MC1.26.60.05.zip`](https://github.com/troveminecraft/ShanHai/releases/tag/v0.4.24-rc.1) |
| 1.26.51.01 | 26.51.9 | `mountains-and-seas-0.4.0-Windows-MC1.26.51.01.zip` |
| 1.26.20.04 | 26.20.7 | `mountains-and-seas-0.4.0-Windows-MC1.26.20.04.zip` |


0.4.0 支持 **Minecraft for Windows 1.26.51.01 / LeviLamina 26.51.9** 与 **1.26.20.04 / LeviLamina 26.20.7** 两套客户端组合，需要支持 AVX2 的 Windows x64 电脑。可通过 LeviLauncher 管理游戏实例和模组。

1. 在 [26.60 预发布页](https://github.com/troveminecraft/ShanHai/releases/tag/v0.4.24-rc.1) 或 [0.4.0 下载页](https://github.com/troveminecraft/ShanHai/releases/tag/v0.4.0) 选择与上表游戏版本对应的 ZIP。
2. 完全退出 Minecraft，在 LeviLauncher 对应实例的模组管理中导入 ZIP。
3. 确认模组已启用，启动游戏，创建一个普通新世界；不要选择超平坦。

请下载 Releases 中的安装包，GitHub 自动生成的 **Source code** 是源码。安装包已带齐运行依赖，无需另装 Python 或 Node.js，也不要只复制 DLL。

模组管理中的名称为 **mountains-seas**，作者为 **peakarma**。LeviLauncher 1.2.0-beta.7 起，模组清单的 `name` 不允许 `&`，因此安装目录改为 `mods/mountains-seas`。从旧版升级时，先完全退出 Minecraft，把旧的 `mods/mountains&seas`（更早的 `mods/karma-worldgen-client`）文件夹备份并移出 `mods`，再导入新包；把旧目录的 `client-config.json` 和 `seed-cache` 复制到新目录。不要同时启用两个条目。

本次更新见 [更新记录](CHANGELOG.md)，生成和存档机制见 [说明](docs/RUNTIME.md)。

## 0.4.0 更新

新世界新增黑森林、苍白之园、樱花树林和红树林沼泽，两套游戏版本均支持；1.26.51.01 另有斑驳森林，包含彩色杨树、倒木和层架蘑菇。森林按现有气候、坡度与海拔选择位置，少量大型树木仅在局部出现。

苍白橡树生成原生自然嘎枝之心；红树林根保留次方块层的水。林地府邸要求真实黑森林。`/karma` 新增 141–144，26.51 额外提供 145；原编号和可选传送模式保持不变。

新世界使用 **2.217** 配方和固定的游戏能力配置，旧世界继续使用保存的配方与地形，包括 2.216。包含 26.51 专属森林内容的世界不能在 26.20 打开。海平面保持 Y100，建造范围保持 Y-64..511。同时修复切换世界时复用错误群系表，以及中文路径下的种子准备问题。

密集地形、大视距和原生结构处理仍可能带来加载延迟。嘎枝之心的夜间行为及新增森林的保存、重载行为仍需扩大各兼容版本的覆盖。


## 使用前

**0.4.0 是公开测试版本。** 结构与复杂坡地的衔接仍可能出现异常，欢迎带上种子、坐标和截图反馈。建议备份存档，并用新世界体验；已经生成的原版区块不会自动变成新地形。

继续游玩模组世界时，请保持模组启用。这个安装包仅用于上面列出的 Windows 客户端环境，不适用于 BDS、Android 或 Java 版。

## 源码

主线包含 0.4.24 的地形内核、结构生成、Windows 接口和构建脚本。种子生成需要用到 Python 与 JavaScript，它们也是模组的一部分。构建方法见 [BUILDING.md](docs/BUILDING.md)。

第三方组件及许可见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。项目原创代码采用 [MIT 协议](LICENSE)；第三方组件及派生资源保留各自许可。安装包不包含 Minecraft 游戏本体或原版结构资源，结构模板从本机游戏读取。

本系列基于 0.1.13 的源码重新实现：新世界海面 Y100、Y60～100 内陆盆地、海拔与覆雪变种、三档裂谷和火山海岸接触带。0.1.14/0.1.15 实验世界请使用留存的对应版本，不静默迁移。

已有 0.1.16 模组世界保持原配方，不重写已有区块。日志中的版本应与安装包一致，随后模组启用成功；若启用失败，请连同日志与 `diagnostics/game-image.json` 反馈。
