# Windows 客户端开发

0.4.24 预发布版适配 Minecraft 1.26.60.05 和 LeviLamina 26.60.6。完整构建和离线回归步骤见[构建文档](BUILDING.md)。请从 `v0.4.0` 标签构建 26.20 或 26.51 的旧版客户端。

## 代码位置

| 路径 | 用途 |
| --- | --- |
| `src/native/` | 地形、水系、洞穴、矿石和植被 |
| `src/recipe/` | 冻结配方的只读版本与能力配置 |
| `src/native/hydrology/`、`src/native/features/` | 有独立输入输出与缓存所有权的水系、植被、矿脉和地表处理 |
| `src/runtime/` | 世界资源、区块请求合并、结构状态与原生钩子边界 |
| `src/rules/` | 共享结构规则 |
| `src/persistence/` | 结构数据保存 |
| `experiments/vanilla-structure-runtime/` | 结构规划和放置接口 |
| `ports/windows-client/` | 客户端游戏接口、世界创建和种子服务 |
| `tools/` | 种子、区域数据生成工具 |
| `tests/` | 规则测试和固定输入 |
| `data/` | 种子模板、矿石规则和模型数据 |

地形内核和结构接口使用 C++。客户端创建世界时，由 Python 种子服务调用区域生成工具，通过 Node.js 执行 `tools/seed/build.mjs` 准备种子配置，再调用原生内核。

各模块的可写数据、缓存寿命、生成阶段顺序与线程约束见[内核边界](KERNEL_BOUNDARY.md)。拆分模块时保留同一配方的方块输出，并用独立进程、不同生成顺序复查；不要把结构原生对象传入后台纯计算任务。

`data/runtime-template.json` 是运行格式和方块表模板；`tests/fixtures/void-world/level.dat` 是创建世界所需的最小模板，不含玩家数据或区块。
