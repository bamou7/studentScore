# 学生成绩管理与学业预警系统

基于 **C++17 + Qt 6 Widgets** 的 Windows 单机桌面应用。系统将学生、课程、四项过程成绩、总评、查询统计和学业预警连成一条完整业务链，并支持导出真正的 `.xlsx` 工作簿。

> 这是《高级程序设计实践》的课程设计作品 **v2.3**，正在收集反馈。欢迎通过 [Issues](https://github.com/bamou7/studentScore/issues) 指出问题或提出建议。

## 界面预览

### 查询统计

![查询统计页面](docs/images/query-stats.png)

### 学业预警

![学业预警页面](docs/images/warning.png)

### 成绩录入

![成绩录入页面](docs/images/score-entry.png)

### 系统架构

![系统总体架构](docs/images/architecture.png)

更多设计图和运行截图在 [docs/images](docs/images) 中。

## 功能

- **学生管理**：按学号、姓名搜索，新增、编辑、删除；支持多选批量删除；已有成绩的学生不允许删除。
- **课程管理**：管理课程号、课程名、学分和平时 / 实验 / 期中 / 期末四项权重；权重非负且合计必须为 100；修改权重后总评自动重算。
- **过程成绩与总评**：按学生和课程录入四项 0–100 的过程成绩，回填已有记录；总评按课程权重自动计算，不需要手工填写。
- **查询统计**：学生、课程、关键字、总评区间组合筛选；统计记录数、平均、最高、最低、及格率；提供不及格记录、五级分布和筛选内排名。
- **学业预警**：按不及格门数和学分加权平均分生成红色 / 黄色 / 正常状态，并显示具体课程和分数原因；阈值可配置。
- **数据持久化**：数据保存在程序目录 `data/student_scores.json`；支持自动保存、手动保存和重新加载。
- **Excel 导出**：导出当前筛选结果，工作表“成绩明细”，九列数据；表头加粗、冻结首行、自动筛选、数值格式 0.00。
- **四种演示视角**：学生、老师、辅导员、管理员拥有不同的可见页签、数据范围和编辑权限。

## 演示身份（不是真实登录）

当前版本是**演示身份模式**，启动时选择身份，不需要密码，也不等同于真实认证。

| 页面 / 能力 | 学生 | 老师 | 辅导员 | 管理员 |
|---|---|---|---|---|
| 学生管理 | 不可进入 | 只读 | 可编辑 | 可编辑 |
| 课程管理 | 不可进入 | 可编辑 | 可编辑 | 可编辑 |
| 成绩录入 | 不可进入 | 可编辑 | 只读 | 可编辑 |
| 查询统计 | 仅本人 | 全部 · 只读 | 全部 · 只读 | 全部 · 只读 |
| 学业预警 | 仅本人 · 只读 | 全部 · 规则只读 | 全部 · 可设规则 | 全部 · 可设规则 |

学生只显示本人数据；老师、辅导员、管理员当前都能看到全部数据，尚未按授课课程、班级或院系进一步限制。界面权限集中在 `common/include/permissions.h`，后续可以接入登录认证。

## 下载体验

到 [Releases](https://github.com/bamou7/studentScore/releases) 下载：

- `studentScore_v2.3_portable.zip`：**免安装版**。解压后运行 `studentScore.exe`；不要只单独复制 exe，Qt 运行库、平台插件和 `data/` 要保持在同一目录。
- `studentScore_v2.3_Setup.exe`：**安装版**。安装过程不需要管理员权限；可能显示“未知发布者”提示，请先核对 `SHA256SUMS.txt` 中的校验值。
- `SHA256SUMS.txt`：发布附件的 SHA-256 校验值。

免安装版包含所需 Qt 运行库，**不需要安装 Qt、数据库或联网**。支持 Windows 10 / 11 64 位。

## 从源码构建

已验证环境：Qt 6.12.1（MinGW 64-bit）、MinGW GCC 15.1.0、CMake 3.30.5、MinGW Makefiles。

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

各模块的自动测试代码保留在 `tests/` 目录中：

- `student/tests`：学生管理 27 项
- `course/tests`：课程管理 11 项
- `query/tests`：查询统计 16 项
- `warning/tests`：学业预警 12 项
- `app/tests`：会话、权限与主窗口 17 项

v2.3 的最终测试日志记录为 **83 passed / 0 failed / 0 skipped**（包含各套件的初始化与清理项）。测试重点包括：重复学号、空字段、权重不等于 100、成绩越界、删除保护、区间边界、同分排名、学生仅本人、预警阈值和 Excel 导出。

## 项目结构

```text
studentScore/
├── app/                     # 程序入口、MainWindow、RoleSelectDialog、主窗口测试
├── common/
│   ├── include/             # 数据结构、DataStore、UserSession、Permissions
│   └── src/                 # DataStore 实现（JSON 存取、校验、统计计算）
├── student/                 # 学生管理页面与测试
├── course/                  # 课程管理页面与测试
├── score/                   # 成绩录入页面
├── query/                   # 查询统计与 Excel 导出
├── warning/                 # 学业预警页面、WarningCalculator 与测试
├── third_party/QXlsx/       # 第三方 Excel 库（MIT，含 LICENSE）
├── docs/
│   ├── images/              # 截图、架构图、数据模型图、流程图
│   └── USER_GUIDE.md        # 发布版使用手册
├── .github/ISSUE_TEMPLATE/  # 反馈模板
├── .gitignore
├── CMakeLists.txt
└── README.md
```

## 已知限制

- 身份选择只是演示模式，没有真实密码、账号表或登录认证。
- 权限判断主要集中在界面层，`DataStore` 接口本身不接收 `UserSession`；若面向真实多用户环境，需要在业务层强制校验。
- 老师、辅导员和管理员目前都能看到全部数据；后续应结合登录账号限制课程、班级或院系范围。
- 单机单用户、无数据库、无联网；数据文件位于 exe 同级的 `data/student_scores.json`，所在目录需要可写。
- 启动时若已有数据文件损坏，当前实现会重建示例数据；后续应先备份损坏文件再恢复。
- QXlsx 的冻结首行、自动筛选通过保存后补写 OOXML 节点实现；升级 Qt 或 QXlsx 时需要做回归测试。
- 预警规则为 v1 简化规则（默认及格线 60、平均线 60、不及格门数 2）；正式使用应以学校正式文件为准。
- 当前只支持单数据文件、单学期视图；导出只包含当前查询的明细行，不包含统计汇总页。

## 欢迎反馈

这个项目是课程设计作品，仍在学习阶段。我特别想听到：

- 按 README 的步骤，能否成功构建并运行？使用的 Windows / Qt / 编译器版本是什么？如果失败，哪一步报了什么错？
- 学生、老师、辅导员、管理员四种视角下，可见页面和可编辑范围是否符合直觉？
- 总评权重、学分加权平均、筛选内排名、同分排名和预警规则有没有问题？
- 界面布局、操作流程、错误提示是否清楚？
- 代码结构、测试、异常处理和可扩展性还可以怎么改进？

如果有问题，请直接开一个 [Issue](https://github.com/bamou7/studentScore/issues)；有具体的复现步骤、截图或日志最好。也可以先使用 [反馈模板](https://github.com/bamou7/studentScore/issues/new?template=feedback.md)。

## 许可证

本项目自写代码采用 [MIT License](LICENSE)，Copyright (c) 2026 bamou7。

## 第三方许可

本项目的真实 `.xlsx` 导出使用 [QXlsx](https://github.com/QtExcel/QXlsx) v1.5.1.1（MIT License）。第三方源码和许可证原文保留在 `third_party/QXlsx/`，其中 `third_party/QXlsx/LICENSE` 是原始许可证。
