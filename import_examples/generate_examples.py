from pathlib import Path

from openpyxl import Workbook
from openpyxl.styles import Alignment, Border, Font, PatternFill, Side
from openpyxl.utils import get_column_letter


ROOT = Path(__file__).resolve().parent

HEADER_FILL = PatternFill("solid", fgColor="1F4E78")
HEADER_FONT = Font(name="Microsoft YaHei", size=11, bold=True, color="FFFFFF")
DATA_FONT = Font(name="Microsoft YaHei", size=11)
THIN = Side(style="thin", color="B7C9E2")
BORDER = Border(left=THIN, right=THIN, top=THIN, bottom=THIN)


def display_width(value) -> int:
    text = "" if value is None else str(value)
    return sum(2 if ord(ch) > 127 else 1 for ch in text)


def write_workbook(file_name: str, sheet_name: str, headers: list[str], rows: list[list],
                   numeric_columns: set[int] | None = None, decimal_columns: set[int] | None = None):
    numeric_columns = numeric_columns or set()
    decimal_columns = decimal_columns or set()
    wb = Workbook()
    ws = wb.active
    ws.title = sheet_name
    ws.append(headers)
    for row in rows:
        ws.append(row)

    for col in range(1, len(headers) + 1):
        header_cell = ws.cell(row=1, column=col)
        header_cell.fill = HEADER_FILL
        header_cell.font = HEADER_FONT
        header_cell.alignment = Alignment(horizontal="center", vertical="center")
        header_cell.border = BORDER
    for r in range(2, len(rows) + 2):
        for c in range(1, len(headers) + 1):
            cell = ws.cell(row=r, column=c)
            cell.font = DATA_FONT
            cell.border = BORDER
            cell.alignment = Alignment(
                horizontal="right" if (c - 1) in numeric_columns else "left",
                vertical="center",
            )
            if (c - 1) in numeric_columns:
                cell.number_format = "0.00" if (c - 1) in decimal_columns else "0"

    for col in range(1, len(headers) + 1):
        max_width = max(display_width(ws.cell(row=r, column=col).value)
                        for r in range(1, len(rows) + 2))
        ws.column_dimensions[get_column_letter(col)].width = min(max(max_width + 4, 10), 42)
    ws.row_dimensions[1].height = 24
    ws.freeze_panes = "A2"
    if rows:
        ws.auto_filter.ref = f"A1:{get_column_letter(len(headers))}{len(rows) + 1}"
    wb.save(ROOT / file_name)


def main():
    ROOT.mkdir(parents=True, exist_ok=True)

    # 学生：3 条更新演示数据中的已有学生，1 条新增。
    write_workbook(
        "正确_学生信息.xlsx", "学生信息",
        ["学号", "姓名", "班级", "专业"],
        [
            ["20260001", "张三", "计科2401", "计算机科学与技术"],
            ["20260002", "李四", "计科2401", "计算机科学与技术"],
            ["20260003", "王五", "软工2401", "软件工程"],
            ["20260004", "赵六", "计科2401", "计算机科学与技术"],
        ],
    )
    write_workbook(
        "错误_学生信息_缺专业列.xlsx", "学生信息",
        ["学号", "姓名", "班级"],
        [
            ["20260001", "张三", "计科2401"],
            ["20260004", "赵六", "计科2401"],
        ],
    )

    # 课程：2 条更新演示数据中的已有课程，1 条新增。
    write_workbook(
        "正确_课程信息.xlsx", "课程信息",
        ["课程号", "课程名", "学分", "平时权重", "实验权重", "期中权重", "期末权重"],
        [
            ["C001", "C++程序设计", 4, 20, 20, 20, 40],
            ["C002", "高等数学", 3, 30, 0, 20, 50],
            ["C003", "数据结构", 3, 20, 20, 20, 40],
        ],
        numeric_columns={2, 3, 4, 5, 6},
    )
    write_workbook(
        "错误_课程信息_列名错误.xlsx", "课程信息",
        ["课程号", "课程名", "学分", "平时权重", "实验权重", "期中权重", "期末成绩"],
        [
            ["C001", "C++程序设计", 4, 20, 20, 20, 40],
            ["C003", "数据结构", 3, 20, 20, 20, 40],
        ],
        numeric_columns={2, 3, 4, 5, 6},
    )

    # 成绩：只使用演示数据中已存在的学生、课程和姓名、课程名；
    # 总评按当前权重计算：C001 为 20/20/20/40，C002 为 30/0/20/50。
    write_workbook(
        "正确_成绩.xlsx", "成绩明细",
        ["学号", "姓名", "课程号", "课程名", "平时", "实验", "期中", "期末", "总评"],
        [
            ["20260001", "张三", "C001", "C++程序设计", 82, 88, 76, 92, 86.00],
            ["20260002", "李四", "C002", "高等数学", 70, 0, 80, 60, 67.00],
        ],
        numeric_columns={4, 5, 6, 7, 8},
        decimal_columns={8},
    )
    write_workbook(
        "错误_成绩_缺总评列.xlsx", "成绩明细",
        ["学号", "姓名", "课程号", "课程名", "平时", "实验", "期中", "期末"],
        [
            ["20260001", "张三", "C001", "C++程序设计", 82, 88, 76, 92],
            ["20260002", "李四", "C002", "高等数学", 70, 0, 80, 60],
        ],
        numeric_columns={4, 5, 6, 7},
    )


if __name__ == "__main__":
    main()
