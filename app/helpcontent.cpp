#include "helpcontent.h"

#include "appinfo.h"
#include "dataexcel.h"

#include <QString>

namespace {

QString escapedFormatHint(DataExcel::Kind kind)
{
    QString text = DataExcel::formatHint(kind);
    text.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    text.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    text.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    text.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    return text;
}

} // namespace

QString HelpContent::userGuideHtml()
{
    QString html = QStringLiteral(R"HTML(
<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<style>
body { font-family: "Microsoft YaHei", "Segoe UI", sans-serif; font-size: 10.5pt; color: #202830; }
h1 { color: #1f4e78; font-size: 19pt; margin-bottom: 4px; }
h2 { color: #1f4e78; font-size: 14pt; margin-top: 20px; margin-bottom: 6px; }
h3 { color: #2f5f86; font-size: 11.5pt; margin-top: 12px; margin-bottom: 4px; }
table { border-collapse: collapse; margin-top: 6px; margin-bottom: 8px; }
th { background-color: #d9eaf7; color: #1f3a5f; padding: 5px; border: 1px solid #9db8cf; }
td { padding: 5px; border: 1px solid #b7c9e2; vertical-align: top; }
code { background-color: #eef3f8; color: #7a1f1f; }
pre { background-color: #f3f7fb; border: 1px solid #c7d6e4; padding: 8px; color: #243746; }
.note { color: #5a6672; }
.warn { color: #9b1c1c; }
</style>
</head>
<body>
<h1>学生成绩管理与学业预警系统 · 使用说明</h1>
<p>版本 v@@VERSION@@　｜　作者 <a href="@@AUTHOR_URL@@">@@AUTHOR@@</a>　｜　<a href="@@REPOSITORY_URL@@">项目主页</a>　｜　<a href="@@RELEASES_URL@@">发布页面</a></p>

<h2>目录</h2>
<ul>
<li><a href="#start">1. 快速开始与身份权限</a></li>
<li><a href="#data">2. 数据菜单与文件保存</a></li>
<li><a href="#students">3. 学生管理</a></li>
<li><a href="#courses">4. 课程管理</a></li>
<li><a href="#scores">5. 成绩录入</a></li>
<li><a href="#query">6. 查询统计</a></li>
<li><a href="#warnings">7. 学业预警</a></li>
<li><a href="#import">8. 导入数据与自动识别</a></li>
<li><a href="#export">9. 导出数据</a></li>
<li><a href="#shortcuts">10. 快捷键</a></li>
<li><a href="#update">11. 检查更新与关于</a></li>
<li><a href="#faq">12. 常见问题</a></li>
</ul>

<h2 id="start">1. 快速开始与身份权限</h2>
<p>启动程序后先选择“学生 / 老师 / 辅导员 / 管理员”身份，再进入主窗口。学生身份还需要选择一名学生作为“我自己”。以后可以在“身份”菜单中切换身份或退出。</p>
<table>
<tr><th>功能</th><th>学生</th><th>老师</th><th>辅导员</th><th>管理员</th></tr>
<tr><td>学生管理</td><td>不可进入</td><td>只读</td><td>新增、编辑、删除</td><td>新增、编辑、删除</td></tr>
<tr><td>课程管理</td><td>不可进入</td><td>可管理</td><td>可管理</td><td>可管理</td></tr>
<tr><td>成绩录入</td><td>不可进入</td><td>可录入、修改、删除</td><td>只读</td><td>可录入、修改、删除</td></tr>
<tr><td>查询统计</td><td>仅本人，只读</td><td>全部数据，只读</td><td>全部数据，只读</td><td>全部数据，只读</td></tr>
<tr><td>学业预警</td><td>仅本人状态</td><td>查看全部</td><td>查看全部，可调整规则</td><td>查看全部，可调整规则</td></tr>
<tr><td>导入数据</td><td>无</td><td>课程、成绩</td><td>学生、课程</td><td>全部</td></tr>
<tr><td>导出数据</td><td>仅导出本人成绩</td><td>全部类型</td><td>全部类型</td><td>全部类型</td></tr>
</table>

<h2 id="data">2. 数据菜单与文件保存</h2>
<p>“数据”菜单集中了保存、重新加载、导入和导出功能。编辑后数据会自动保存；也可以按 <code>Ctrl+S</code> 手动保存。</p>
<table>
<tr><th>菜单项</th><th>快捷键</th><th>作用</th></tr>
<tr><td>保存数据</td><td>Ctrl+S</td><td>把当前数据保存到程序所在目录的 <code>data/student_scores.json</code>（学生身份不显示）</td></tr>
<tr><td>重新加载</td><td>F5</td><td>丢弃内存中的未保存改动，重新读取数据文件（学生身份不显示）</td></tr>
<tr><td>导入学生 / 课程 / 成绩</td><td>Ctrl+Alt+1、Ctrl+Alt+2、Ctrl+Alt+3</td><td>显示格式提示窗口后选择 .xlsx 文件，自动识别表头并整批导入</td></tr>
<tr><td>导出学生 / 课程 / 成绩</td><td>Ctrl+Alt+4、Ctrl+Alt+5、Ctrl+Alt+6</td><td>导出 .xlsx；导出成绩前可选择学生和课程筛选</td></tr>
</table>
<p class="note">数据只保存在本机，不会自动上传到网络。请在升级、重装或清理程序目录前备份 <code>data/student_scores.json</code>。覆盖安装会保留已有数据文件。</p>

<h2 id="students">3. 学生管理</h2>
<p>进入“学生管理”页签后，可在表格上方搜索学号或姓名。编辑身份可见的操作按钮从左到右为：<b>新增、编辑、多选、删除</b>；导入功能已统一移至“数据 → 导入数据 → 导入学生”。</p>
<ul>
<li><b>新增</b>：填写学号、姓名、班级、专业，四项都必填；学号不能与已有学生重复。</li>
<li><b>编辑</b>：先选中一行再点击编辑；学号创建后不可修改，可改姓名、班级、专业。</li>
<li><b>多选</b>：点击后表格出现“选择”复选框，可勾选多名学生；“删除”会一次处理选中的学生。再次点击多选按钮回到单选。</li>
<li><b>删除</b>：已经有成绩记录的学生不能被删除，需要先处理对应成绩。</li>
<li>老师身份只读：只能查看、搜索和选择，不显示新增、编辑、多选、删除。</li>
</ul>

<h2 id="courses">4. 课程管理</h2>
<p>“课程管理”页签顶部同样有搜索框和操作栏：<b>新增、编辑、多选、删除</b>；导入课程位于“数据 → 导入数据 → 导入课程”。</p>
<ul>
<li>课程字段：课程号、课程名、学分、平时权重、实验权重、期中权重、期末权重。</li>
<li>学分必须大于 0；四项权重必须在 0–100 之间，且合计为 100（允许 0.01 以内的浮点误差）。权重不需要输入百分号。</li>
<li><b>多选</b>：点击后显示“选择”复选框并支持 Ctrl/Shift 多选；默认是单选，不显示复选框。</li>
<li>修改已有课程的权重后，已有成绩的总评和学业预警会自动按新权重重算；不需要手动改成绩记录。</li>
<li>已经有成绩记录的课程不能删除，需要先删除对应成绩。</li>
</ul>

<h2 id="scores">5. 成绩录入</h2>
<p>“成绩录入”页上方的操作栏也是 <b>新增、编辑、多选、删除</b>；导入成绩位于“数据 → 导入数据 → 导入成绩”。</p>
<ul>
<li>表单先选择学生和课程，再填写平时、实验、期中、期末四项成绩（0–100），系统实时计算总评。</li>
<li><b>新增</b>：自动切换到第一个尚未录入成绩的学生与课程组合，填写四项成绩后点击表单里的<b>保存</b>。</li>
<li><b>编辑</b>：先在下方成绩记录表中选中一条记录，再点击编辑，会把该记录载入上方表单；修改后点击<b>保存</b>。</li>
<li><b>保存</b>：当前学生和课程没有记录时新增，已有记录时更新。总评不单独存储，始终按当前权重计算。</li>
<li><b>多选</b>：在下方成绩记录表中开启多选；<b>删除</b>会删除表中选中的一条或多条记录。没有选中表格行时，删除当前表单对应的学生和课程的成绩。</li>
<li>辅导员只读；学生不可进入本页。</li>
</ul>

<h2 id="query">6. 查询统计</h2>
<p>“查询统计 / 我的成绩”页提供学生、课程、姓名或学号搜索、总评区间筛选、平均分/最高分/最低分/及格率统计、五级成绩分布和当前筛选结果内的学分加权平均分排名。</p>
<ul>
<li>学生只能看到本人的成绩、统计、排名和不及格记录；老师、辅导员、管理员可查看全部数据。</li>
<li>本页只读，不修改成绩。Excel 导出已统一移至“数据 → 导出数据 → 导出成绩”，可选择学生和课程。</li>
<li>不及格统计和原及格率按预警规则中的及格线判断；五级分布固定按 90 / 80 / 70 / 60 分界。</li>
</ul>

<h2 id="warnings">7. 学业预警</h2>
<p>“学业预警 / 我的预警”页根据预警规则实时计算每名学生的预警等级：</p>
<ul>
<li><b>红色预警</b>：不及格门数达到“不及格门数预警线”，或已有成绩时学分加权平均分低于平均分预警线。</li>
<li><b>黄色预警</b>：未达到红色条件，但至少有 1 门课程不及格（低于及格线）。</li>
<li><b>正常</b>：没有不及格课程，且加权平均分不低于平均分预警线；暂无成绩的学生不按平均分判警。</li>
<li>默认规则：及格线和平均分预警线均为 60 分，不及格门数预警线为 2 门。辅导员和管理员可在预警页调整规则，保存后立即重算。</li>
<li>课程权重、成绩或学生发生变化时，预警结果会自动刷新。</li>
</ul>

<h2 id="import">8. 导入数据与自动识别</h2>
<p>从“数据 → 导入数据”选择学生、课程或成绩，程序先弹出一个带格式说明的窗口，再选择 <code>.xlsx</code> 文件。只读取第一张工作表；不支持 .xls、CSV、加密或损坏文件。</p>
<p><b>自动识别表头：</b>在前 20 行内查找表头；列顺序不限；识别常见别名（如“平时成绩”识别为“平时”、“课程编号”识别为“课程号”、“学生姓名”识别为“姓名”）；多余列忽略。缺少必需列、同一字段重复出现或数据无效时整批不报入，不会修改已有数据。</p>
<p>导入按主键 upsert：学生按学号，课程按课程号，成绩按“学号+课程号”。文件内主键重复会报错并整批回滚；成功后提示新增和更新数量，并自动刷新页面、保存数据。</p>

<h3>学生信息格式</h3>
<pre>@@HINT_STUDENTS@@</pre>
<h3>课程信息格式</h3>
<pre>@@HINT_COURSES@@</pre>
<h3>成绩格式</h3>
<pre>@@HINT_SCORES@@</pre>

<p class="note">成绩导入中的学号和课程号必须已存在，不会自动创建学生或课程；姓名、课程名必须与系统现有记录一致；总评必须等于按当前课程权重重新计算并显示到两位小数的结果，总评只用于校验、不会直接写入数据库。</p>
<p>各页表格里的“选择”复选框列只是界面控件，不是导入列；查询页导出的“成绩明细”工作簿可直接用于导入成绩。</p>

<h2 id="export">9. 导出数据</h2>
<p>从“数据 → 导出数据”选择学生、课程或成绩。导出文件为真正的 .xlsx 工作簿，含表头样式、冻结首行、自动筛选和列宽，可直接再次导入对应数据。</p>
<ul>
<li><b>导出学生</b>：工作表“学生信息”，列为 学号、姓名、班级、专业。</li>
<li><b>导出课程</b>：工作表“课程信息”，列为 课程号、课程名、学分、平时权重、实验权重、期中权重、期末权重。</li>
<li><b>导出成绩</b>：先弹出筛选窗口，分别选择学生和课程（可选“全部”或某一项）；工作表“成绩明细”，列为 学号、姓名、课程号、课程名、平时、实验、期中、期末、总评。总评由系统按当前权重重算。</li>
<li>学生身份只能选择本人导出成绩，不能导出其他学生或学生/课程名单。</li>
<li>取消文件对话框不会生成文件；当前筛选没有成绩时会提示，不生成空文件。</li>
</ul>

<h2 id="shortcuts">10. 快捷键</h2>
<table>
<tr><th>快捷键</th><th>功能</th></tr>
<tr><td>F1</td><td>打开本使用说明</td></tr>
<tr><td>Ctrl+S</td><td>保存数据（非学生身份）</td></tr>
<tr><td>F5</td><td>重新加载数据文件（非学生身份）</td></tr>
<tr><td>Ctrl+Alt+1、Ctrl+Alt+2、Ctrl+Alt+3</td><td>导入学生 / 课程 / 成绩（按身份权限可用）</td></tr>
<tr><td>Ctrl+Alt+4、Ctrl+Alt+5、Ctrl+Alt+6</td><td>导出学生 / 课程 / 成绩（学生只能导出本人成绩）</td></tr>
</table>

<h2 id="update">11. 检查更新与关于</h2>
<p>程序启动后会在后台自动检查 GitHub 上的最新正式版本；也可以点击“帮助 → 检查更新…”手动检查。检查只读取发布信息，不会在后台自动下载或安装程序。</p>
<ul>
<li>发现更高版本时显示当前版本、最新版本和更新说明，并可点击“打开发布页面”前往 GitHub Releases 手动下载。</li>
<li>当前已经是最新版本时，手动检查会提示无需更新；自动检查则保持安静。</li>
<li>检查更新需要访问 GitHub；如果网络不可用或 GitHub API 限流，可稍后重试或直接打开项目发布页面。</li>
<li>“帮助 → 关于…”显示当前版本、作者 bamou7、项目主页以及使用的 Qt / QXlsx 组件信息。</li>
</ul>

<h2 id="faq">12. 常见问题</h2>
<h3>导入时提示表头错误怎么办？</h3>
<p>请对照“帮助 → 导入格式说明”检查必需列。表头可以通过常见别名和不同列顺序自动识别，但必需字段不能缺失、不能被识别成两个不同的列；表头行必须在前 20 行内，数据从表头下一行连续开始。</p>
<h3>导入失败后数据被改了吗？</h3>
<p>没有。所有导入先在内存中校验整份文件，失败时整批不修改，数据库和页面保持原样。</p>
<h3>为什么成绩总评改了却提示不一致？</h3>
<p>总评由系统按当前课程权重重算并显示到两位小数。请先在课程管理确认权重，再重新计算或使用导出文件中的总评。</p>
<h3>数据保存在哪里？</h3>
<p>保存在程序所在目录的 <code>data/student_scores.json</code>。程序编辑后会自动保存；便携版、安装版各自使用自己安装目录的数据，请备份这个文件。</p>
<h3>为什么我点不了新增、导入或编辑？</h3>
<p>这些操作依赖当前身份权限和页面状态。学生为只读；老师不能改学生和预警规则；辅导员不能录入成绩。请从“身份”菜单切换，或根据提示先选择表格行/补全基础数据。</p>
</body>
</html>
)HTML");

    html.replace(QStringLiteral("@@VERSION@@"), AppInfo::version());
    html.replace(QStringLiteral("@@AUTHOR@@"), AppInfo::authorName());
    html.replace(QStringLiteral("@@AUTHOR_URL@@"), AppInfo::authorUrl());
    html.replace(QStringLiteral("@@REPOSITORY_URL@@"), AppInfo::repositoryUrl());
    html.replace(QStringLiteral("@@RELEASES_URL@@"), AppInfo::releasesUrl());
    html.replace(QStringLiteral("@@HINT_STUDENTS@@"),
                 escapedFormatHint(DataExcel::Kind::Students));
    html.replace(QStringLiteral("@@HINT_COURSES@@"),
                 escapedFormatHint(DataExcel::Kind::Courses));
    html.replace(QStringLiteral("@@HINT_SCORES@@"),
                 escapedFormatHint(DataExcel::Kind::Scores));
    return html;
}
