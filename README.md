# 学生成绩管理与学业预警系统

基于 **C++17 + Qt 6 Widgets** 的 Windows 单机桌面应用。系统将学生、课程、四项过程成绩、总评、查询统计和学业预警连成一条完整业务链，并支持通过 Excel 批量导入、导出学生、课程和成绩。

> 这是《高级程序设计实践》的课程设计作品，目前源码版本为 **v2.5（2.5.0）**，正在收集反馈。欢迎通过 [Issues](https://github.com/bamou7/studentScore/issues) 指出问题或提出建议。

## 界面预览

以下截图来自 v2.5（2.5.0），示例数据也以当前版本为准。

### 查询统计

![查询统计页面](docs/images/query-stats.png)

### 学业预警

![学业预警页面](docs/images/warning.png)

### 成绩录入

![成绩录入页面](docs/images/score-entry.png)

### 帮助与使用说明

![帮助与使用说明窗口](docs/images/help-guide.png)

### 导入学生数据

![导入学生数据窗口](docs/images/import-students.png)

### 导出成绩

![导出成绩前的筛选](docs/images/export-scores-dialog.png)

![导出的成绩工作表](docs/images/excel-export.png)

### 系统架构

![系统总体架构](docs/images/architecture.png)

更多设计图和运行截图在 [docs/images](docs/images) 中；v2.5 的完整操作说明见 [docs/USER_GUIDE.md](docs/USER_GUIDE.md)。

## 功能

- **学生管理**：按学号、姓名搜索，新增、编辑、删除；支持多选批量删除；已有成绩的学生不允许删除。
- **课程管理**：管理课程号、课程名、学分和平时 / 实验 / 期中 / 期末四项权重；权重非负且合计必须为 100；修改权重后总评自动重算。
- **过程成绩与总评**：按学生和课程录入四项 0–100 的过程成绩，回填已有记录；总评按课程权重自动计算，不需要手工填写。
- **查询统计**：学生、课程、关键字、总评区间组合筛选；统计记录数、平均、最高、最低、及格率；提供不及格记录、五级分布和筛选内排名。
- **学业预警**：按不及格门数和学分加权平均分生成红色 / 黄色 / 正常状态，并显示具体课程和分数原因；阈值可配置。
- **数据持久化**：数据保存在程序目录 `data/student_scores.json`；支持自动保存、手动保存和重新加载。
- **Excel 导入（v2.4）**：统一在 **数据 → 导入数据**；支持学生、课程、成绩三类 `.xlsx`，读取第一张工作表，在前 20 行内定位表头，可识别常见别名与任意列顺序；校验失败时给出错误行列并保持整批数据不变，通过后按主键 upsert。
- **Excel 导出（v2.4）**：统一在 **数据 → 导出数据**；可导出学生、课程、成绩三类工作簿。导出成绩时可先按学生、课程筛选，学生身份仅可导出本人成绩。工作簿带表头样式、冻结首行、自动筛选和列宽，并可直接用于对应导入项。
- **帮助与更新检查（v2.5）**：**帮助 → 使用说明**（`F1`）提供富文本操作手册；可查看三类导入格式说明和关于信息；`检查更新…` 会读取 GitHub Releases 最新正式版。程序启动约 1.5 秒后也会后台检查，发现新版本只提供“打开发布页面”入口，不自动下载或安装。
- **四种演示视角**：学生、老师、辅导员、管理员拥有不同的可见页签、数据范围、操作能力和数据菜单可用项。

## 演示身份（不是真实登录）

当前版本是**演示身份模式**，启动时选择身份，不需要密码，也不等同于真实认证。

| 页面 / 能力 | 学生 | 老师 | 辅导员 | 管理员 |
|---|---|---|---|---|
| 学生管理 | 不可进入 | 只读 | 可编辑 | 可编辑 |
| 课程管理 | 不可进入 | 可编辑 | 可编辑 | 可编辑 |
| 成绩录入 | 不可进入 | 可编辑 | 只读 | 可编辑 |
| 查询统计 | 仅本人 | 全部 · 只读 | 全部 · 只读 | 全部 · 只读 |
| 学业预警 | 仅本人 · 只读 | 全部 · 规则只读 | 全部 · 可设规则 | 全部 · 可设规则 |
| 数据 → 导入数据 | 无 | 课程、成绩 | 学生、课程 | 学生、课程、成绩 |
| 数据 → 导出数据 | 仅本人成绩 | 学生、课程、成绩 | 学生、课程、成绩 | 学生、课程、成绩 |

学生只显示本人数据；老师、辅导员、管理员当前都能看到全部数据，尚未按授课课程、班级或院系进一步限制。界面权限集中在 `common/include/permissions.h`，后续可以接入登录认证。

## 下载体验

到 [Releases](https://github.com/bamou7/studentScore/releases) 下载最新 **v2.5**：

- `studentScore_v2.5_portable.zip`：**免安装版**。解压后运行 `studentScore.exe`；不要只单独复制 exe，Qt 运行库、平台插件、`tls/` 和 `data/` 要保持在同一目录。
- `studentScore_v2.5_Setup.exe`：**安装版**。安装过程不需要管理员权限；可能显示“未知发布者”提示，请先核对 `SHA256SUMS.txt` 中的校验值。
- `SHA256SUMS.txt`：发布附件的 SHA-256 校验值。

日常管理功能离线运行，**不需要安装 Qt、数据库或联网**。只有“检查更新”（包括启动后的自动检查）会访问 GitHub Releases API，不上传本机的学生或成绩数据。支持 Windows 10 / 11 64 位。

## 从源码构建

已验证环境：Qt 6.12.1（MinGW 64-bit，包含 Network 模块）、MinGW GCC 15.1.0、CMake 3.30.5、MinGW Makefiles。

请把 Qt 和 MinGW 加入环境变量，并把源码放在**纯英文路径**下。Qt 安装路径按自己的位置替换：

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_PREFIX_PATH="C:/Qt/6.12.1/mingw_64"
cmake --build build -j
.\build\studentScore.exe
```

如需生成可独立运行的目录，可以再执行 Qt 的 `windeployqt`：

```powershell
windeployqt --release --compiler-runtime .\build\studentScore.exe
```

### 测试

自动测试代码保留在以下目录中：

- `common/tests`：DataStore 批量导入接口
- `student/tests`：学生管理与学生导入
- `course/tests`：课程管理与课程导入
- `score/tests`：成绩录入与成绩导入
- `query/tests`：查询统计与 Excel 导出
- `warning/tests`：学业预警规则
- `app/tests`：会话、权限与主窗口

v2.4 阶段的完整测试记录为 **140 项通过**：学生管理 42、课程管理 25、成绩录入 20、学业预警 12、查询统计 16、会话与权限 17、公共层导入 8。v2.5 的 Release 构建、启动冒烟、帮助内容、版本比较和真实 GitHub Releases 查询已在项目构建记录中验证通过；更新检查只访问公开的版本信息。

## 项目结构

```text
studentScore/
├── app/                     # 程序入口、MainWindow、角色选择、数据菜单、帮助与更新检查
│   ├── dataexcel.*          # Excel 导入 / 导出
│   ├── helpcontent.*        # 使用说明与导入格式帮助
│   ├── updatechecker.*      # GitHub Releases 更新检查
│   └── appinfo.h            # 版本信息
├── common/
│   ├── include/             # 数据结构、DataStore、UserSession、Permissions
│   ├── src/                 # DataStore 实现（JSON 存取、校验、统计、批量导入）
│   └── tests/               # 公共层导入测试
├── student/                 # 学生管理页面与测试
├── course/                  # 课程管理页面与测试
├── score/                   # 成绩录入页面与测试
├── query/                   # 查询统计、排名与成绩明细导出
├── warning/                 # 学业预警页面、WarningCalculator 与测试
├── import_examples/         # 学生 / 课程 / 成绩导入示例 xlsx 与生成脚本
├── third_party/QXlsx/       # 第三方 Excel 库（MIT，含 LICENSE）
├── docs/
│   ├── images/              # 截图、架构图、数据模型图、流程图
│   └── USER_GUIDE.md        # v2.5 用户手册
├── .github/ISSUE_TEMPLATE/  # 反馈模板
├── .gitignore
├── CMakeLists.txt
├── LICENSE
└── README.md
```

## 已知限制

- 身份选择只是演示模式，没有真实密码、账号表或登录认证。
- 权限判断主要集中在界面层，`DataStore` 接口本身不接收 `UserSession`；若面向真实多用户环境，需要在业务层强制校验。
- 老师、辅导员和管理员目前都能看到全部数据；后续应结合登录账号限制课程、班级或院系范围。
- 单机单用户、无数据库；日常功能离线运行，只有更新检查会访问 GitHub。数据文件位于 exe 同级的 `data/student_scores.json`，所在目录需要可写。
- 启动时若已有数据文件损坏，当前实现会重建示例数据；后续应先备份损坏文件再恢复。
- QXlsx 的冻结首行、自动筛选通过保存后补写 OOXML 节点实现；升级 Qt 或 QXlsx 时需要做回归测试。
- 预警规则为 v1 简化规则（默认及格线 60、平均线 60、不及格门数 2）；正式使用应以学校正式文件为准。
- 当前只支持单数据文件、单学期视图；导出数据读取 DataStore 内存数据，不受查询页当前筛选条件影响。
- 更新检查只做“提示并打开 GitHub 发布页”，不自动下载安装包，也不会自动替换程序。

## 欢迎反馈

这个项目是课程设计作品，仍在学习阶段。我特别想听到：

- 按 README 的步骤，能否成功构建并运行？使用的 Windows / Qt / 编译器版本是什么？如果失败，哪一步报了什么错？
- 学生、老师、辅导员、管理员四种视角下，可见页面、可编辑范围和数据导入导出范围是否符合直觉？
- 总评权重、学分加权平均、筛选内排名、同分排名和预警规则有没有问题？
- 界面布局、操作流程、错误提示是否清楚？
- 数据导入的表头识别、错误提示和整批原子行为是否符合实际使用预期？
- 代码结构、测试、异常处理和可扩展性还可以怎么改进？

如果有问题，请直接开一个 [Issue](https://github.com/bamou7/studentScore/issues)；有具体的复现步骤、截图或日志最好。也可以先使用 [反馈模板](https://github.com/bamou7/studentScore/issues/new?template=feedback.md)。

## 许可证

本项目自写代码采用 [MIT License](LICENSE)，Copyright (c) 2026 bamou7。

## 第三方许可

本项目的 `.xlsx` 读写使用 [QXlsx](https://github.com/QtExcel/QXlsx) v1.5.1.1（MIT License）。第三方源码和许可证原文保留在 `third_party/QXlsx/`，其中 `third_party/QXlsx/LICENSE` 是原始许可证。
