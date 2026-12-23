# QXlsx（随工程附带的第三方源码）

- 项目：https://github.com/QtExcel/QXlsx
- 版本：`v1.5.1.1`（下载归档根目录 `QtExcel-QXlsx-8a13e1c`）
- 许可证：MIT，见同目录 `LICENSE`
- 用途：查询统计页导出真实的 Office Open XML `.xlsx` 工作簿。

本目录保留 QXlsx 仓库 `QXlsx/` 子目录的 CMakeLists.txt、`header/`、`source/`、
`cmake/` 等源码文件，另将上游仓库根目录的 `LICENSE` 放在本目录。
未修改 QXlsx 源码。

接入方式遵循上游 `HowToSetProject-cmake.md` 的“add_subdirectory”：

```cmake
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/third_party/QXlsx")
target_link_libraries(studentScore PRIVATE QXlsx::QXlsx)
```

当前工程使用 Qt 6，因此由根 CMake 显式设置 `QT_VERSION_MAJOR=6` 后引入。
