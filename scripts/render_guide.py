"""Build the standalone Chinese guide on Windows with Python 3.10+.

    python -m pip install docutils reportlab
    python scripts/render_guide.py

Only the documentation build uses these packages. Text and code are embedded
with the Windows Microsoft YaHei and Consolas fonts for offline reading.
"""

import os
import re
from dataclasses import dataclass
from pathlib import Path
from xml.sax.saxutils import escape

from docutils import nodes
from docutils.core import publish_doctree
from reportlab.lib.colors import HexColor
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen.canvas import Canvas
from reportlab.platypus import Flowable, Paragraph, Table
from reportlab.platypus import paragraph as paragraph_layout

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "docs/guide.zh-CN.rst"
TARGET = ROOT / "output/pdf/NinaUI-Guide-zh-CN.pdf"
WIDTH, HEIGHT = A4
LEFT = 46
RIGHT = WIDTH - LEFT
SPAN = RIGHT - LEFT
TOP = HEIGHT - 62
BOTTOM = 57
INK = "#152F46"
TEXT = "#213D50"
TEAL = "#006F67"
MUTED = "#4C6578"
LINE = "#D5E2E7"
PALE = "#F1F6F8"


def register_fonts():
    folder = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts"
    for name, file in [("Body", "msyh.ttc"), ("Bold", "msyhbd.ttc"), ("Mono", "consola.ttf")]:
        font = TTFont(name, str(folder / file))
        # The PDF is editable and uses font subsets. Check each installed
        # version's OpenType OS/2.fsType before writing any document data.
        flags = int.from_bytes(font.face.get_table("OS/2")[8:10], "big")
        if flags not in (0, 8):
            raise ValueError(f"{file} does not permit editable subset embedding: {flags:#06x}")
        pdfmetrics.registerFont(font)
        pdfmetrics.registerFontFamily(name, normal=name)


def label(pdf, x, y, text, font="Body", size=10, color=INK, right=False):
    pdf.setFont(font, size)
    pdf.setFillColor(HexColor(color))
    draw = pdf.drawRightString if right else pdf.drawString
    draw(x, y, text)


def rule(pdf, y):
    pdf.setStrokeColor(HexColor(LINE))
    pdf.setLineWidth(0.55)
    pdf.line(LEFT, y, RIGHT, y)


def inline(node):
    # Leaving source-relative paths visible keeps the standalone PDF usable
    # offline without making links to the build machine's filesystem.
    if isinstance(node, nodes.target):
        return ""
    if isinstance(node, nodes.literal):
        value = node.astext()
        face = "Mono" if value.isascii() else "Body"
        return f'<font name="{face}" color="{TEAL}">{escape(value)}</font>'
    if isinstance(node, nodes.reference):
        path = node["refuri"].removeprefix("../")
        return f'<font color="{TEAL}">{escape(node.astext())}（{escape(path)}）</font>'
    if isinstance(node, nodes.Text):
        value = re.sub(r"(?<=[^\x00-\x7f])\n(?=[^\x00-\x7f])", "", str(node))
        return escape(value.replace("\n", " "))
    raise ValueError(f"Unsupported inline markup: {node.tagname}")


def paragraph(node, *, bullet="", cell=False, head=False):
    style = ParagraphStyle(
        "guide", fontName="Bold" if head else "Body", textColor=HexColor(TEXT),
        fontSize=9.6 if cell else 10.5, leading=15 if cell else 18, wordWrap="CJK",
        leftIndent=21 if bullet else 0, bulletFontName="Bold",
        bulletFontSize=10, bulletColor=HexColor(TEAL),
    )
    return Paragraph("".join(map(inline, node)), style, bulletText=bullet or None)


def table(node):
    group = next(node.findall(nodes.tgroup))
    ratios = [col["colwidth"] for col in group.findall(nodes.colspec)]
    if len(set(ratios)) == 1:
        ratios = {2: [34, 66], 3: [21, 17, 62]}.get(len(ratios), ratios)
    rows = []
    for row in group.findall(nodes.row):
        rows.append([[paragraph(p, cell=True, head=not rows) for p in cell] for cell in row])
    widths = [SPAN * value / sum(ratios) for value in ratios]
    return Table(rows, widths, style=[
        ("BACKGROUND", (0, 0), (-1, 0), HexColor("#D8EFEB")),
        ("ROWBACKGROUNDS", (0, 1), (-1, -1), [HexColor(PALE), HexColor("#FFFFFF")]),
        ("LINEBELOW", (0, 0), (-1, -1), .4, HexColor(LINE)),
        ("VALIGN", (0, 0), (-1, -1), "MIDDLE"),
        ("TOPPADDING", (0, 0), (-1, -1), 5),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 6),
    ])


class Code(Flowable):
    """Preserve whitespace in examples and use a CJK font in string literals."""

    def __init__(self, node):
        super().__init__()
        captions = {"cpp": "C++", "powershell": "PowerShell", "sh": "Shell", "cmake": "CMake"}
        # 普通缩进代码块没有语言类；按原文排版，避免新增说明段落中断整本指南生成。
        language = next((name for name in node.get("classes", []) if name in captions), "text")
        self.caption = captions.get(language, "Text")
        self.lines = []
        for line in node.astext().splitlines():
            # Long commands wrap only at option boundaries, using the shell's
            # own continuation marker so both lines can be copied together.
            while language in ("powershell", "sh") and len(line) > 92:
                cut = line.rfind(" -", 0, 89)
                if cut <= len(line) - len(line.lstrip()):
                    break
                self.lines.append(line[:cut] + (" `" if language == "powershell" else " \\"))
                line = "    " + line[cut + 1:]
            self.lines.append(line)

    def wrap(self, width, height):
        self.width = width
        self.height = 36 + len(self.lines) * 13
        return self.width, self.height

    def draw(self):
        pdf = self.canv
        pdf.setFillColor(HexColor(PALE))
        pdf.rect(0, 0, self.width, self.height, stroke=0, fill=1)
        pdf.setFillColor(HexColor(TEAL))
        pdf.rect(0, self.height - 20, 3, 20, stroke=0, fill=1)
        label(pdf, 13, self.height - 15, self.caption, "Bold", 8.5, TEAL)
        y = self.height - 32
        for line in self.lines:
            x = 13
            for part in re.findall(r"[\x00-\x7f]+|[^\x00-\x7f]+", line):
                face = "Mono" if part.isascii() else "Body"
                label(pdf, x, y, part, face, 9.3, INK)
                x += pdfmetrics.stringWidth(part, face, 9.3)
            if x > self.width - 10:
                raise ValueError(f"Code line too wide for the page: {line}")
            y -= 13


@dataclass
class Block:
    item: Flowable
    chapter: int = 0
    title: str = ""
    level: int = 0

    def __post_init__(self):
        _, self.height = self.item.wrap(SPAN, TOP - BOTTOM)
        self.gap = 21 if self.chapter else 10


def blocks(root, chapter=0, level=0):
    for node in root:
        if isinstance(node, nodes.section):
            if not level:
                chapter += 1
            title = node[0].astext()
            prefix = "" if level else f'<font color="{TEAL}">{chapter:02}</font>　'
            style = ParagraphStyle("heading", fontName="Bold", fontSize=13 if level else 17,
                                   textColor=HexColor(INK), leading=20 if level else 26)
            yield Block(Paragraph(prefix + escape(title), style), chapter, title, level)
            yield from blocks(node, chapter, level + 1)
        elif isinstance(node, nodes.paragraph):
            yield Block(paragraph(node))
        elif isinstance(node, (nodes.enumerated_list, nodes.bullet_list)):
            for index, entry in enumerate(node, node.get("start", 1)):
                marker = f"{index}." if isinstance(node, nodes.enumerated_list) else "•"
                for part in entry:
                    yield Block(paragraph(part, bullet=marker))
                    marker = ""
        elif isinstance(node, nodes.literal_block):
            yield Block(Code(node))
        elif isinstance(node, nodes.table):
            title = next(node.findall(nodes.title), None)
            if title:
                yield Block(paragraph(title, head=True))
            yield Block(table(node))
        elif not isinstance(node, (nodes.title, nodes.topic)):
            raise ValueError(f"Unsupported document element: {node.tagname}")


def paginate(items):
    # Minimize uneven page endings while keeping examples and tables whole.
    # Starting a page at a chapter is preferable to splitting a short section.
    count = len(items)
    cost = [float("inf")] * count + [0]
    following = [None] * count
    for start in reversed(range(count)):
        used = 0
        for pos in range(start, count):
            block = items[pos]
            used += block.height + (block.gap if pos > start else 0)
            if used > TOP - BOTTOM:
                break
            end = pos + 1
            if block.chapter or (end < count and isinstance(items[end].item, Table)):
                continue
            score = cost[end] + (TOP - BOTTOM - used) ** 2
            if end < count and not items[end].chapter:
                score += 60000 if isinstance(items[end].item, Code) else 14000
            if score < cost[start]:
                cost[start], following[start] = score, end
    start = 0
    while start < count:
        end = following[start]
        if end is None:
            raise ValueError("The guide has an oversized paragraph, table or code example.")
        yield items[start:end]
        start = end


def cover(pdf, title, intro, entries):
    pdf.bookmarkPage("contents")
    pdf.addOutlineEntry("目录", "contents")
    label(pdf, LEFT, HEIGHT - 58, "C++17   /   C++20     •     WINDOWS   /   UBUNTU", "Mono", 10, TEAL)
    label(pdf, LEFT, HEIGHT - 109, title, "Bold", 29)
    y = HEIGHT - 131
    for block in intro:
        y -= block.height
        block.item.drawOn(pdf, LEFT, y)
        y -= 9
    y -= 22
    label(pdf, LEFT, y, "目录", "Bold", 16)
    label(pdf, RIGHT, y, "单击章节标题跳转", "Body", 9, MUTED, right=True)
    y -= 12
    step = min(30, (y - BOTTOM) / len(entries))
    if step < 21:
        raise ValueError("The table of contents needs another page.")
    for block, page in entries:
        rule(pdf, y)
        base = y - step / 2 - 4
        label(pdf, LEFT, base, f"{block.chapter:02}", "Mono", 11, TEAL)
        label(pdf, LEFT + 33, base, block.title, "Body", 11)
        label(pdf, RIGHT, base, str(page), "Mono", 11, TEAL, right=True)
        pdf.linkAbsolute("", str(block.chapter), (LEFT, y - step, RIGHT, y), thickness=0)
        y -= step


def footer(pdf, page, count):
    rule(pdf, 42)
    if page == 1:
        label(pdf, LEFT, 24, "NinaUI   /   1.1.0", "Body", 9, MUTED)
    else:
        label(pdf, LEFT, 24, "返回目录", "Body", 9, TEAL)
        pdf.linkAbsolute("", "contents", (LEFT, 16, LEFT + 52, 39), thickness=0)
    label(pdf, RIGHT, 24, f"{page:02}  /  {count:02}", "Mono", 10, MUTED, right=True)
    pdf.showPage()


def main():
    register_fonts()
    # ReportLab's CJK line breaker defaults to Japanese punctuation.
    paragraph_layout.ALL_CANNOT_START += "，；：！？％”’》"
    document = publish_doctree(SOURCE.read_text(encoding="utf-8-sig"), settings_overrides={
        "syntax_highlight": "none", "halt_level": 2, "raw_enabled": False, "file_insertion_enabled": False,
    })
    title = document[0].astext()
    items = list(blocks(document))
    first = next(i for i, block in enumerate(items) if block.chapter)
    pages = list(paginate(items[first:]))
    entries = [(block, page) for page, content in enumerate(pages, 2)
               for block in content if block.chapter and not block.level]
    count = len(pages) + 1
    TARGET.parent.mkdir(parents=True, exist_ok=True)
    os.environ.setdefault("SOURCE_DATE_EPOCH", str(int(SOURCE.stat().st_mtime)))
    pdf = Canvas(str(TARGET), pagesize=A4, initialFontName="Body", invariant=1, lang="zh-CN")
    pdf.setTitle(title)
    pdf.setAuthor("NinaUI")
    pdf.setCreator("NinaUI")
    pdf.setSubject("C++17 / C++20 · Windows / Ubuntu")
    cover(pdf, title, items[:first], entries)
    footer(pdf, 1, count)
    current = ""
    for page, content in enumerate(pages, 2):
        if content[0].chapter and not content[0].level:
            current = content[0].title
        label(pdf, LEFT, HEIGHT - 34, title, "Bold", 9, TEAL)
        label(pdf, RIGHT, HEIGHT - 34, current, "Body", 9, MUTED, right=True)
        rule(pdf, HEIGHT - 44)
        y = TOP
        for index, block in enumerate(content):
            y -= block.gap if index else 0
            if block.chapter:
                if not block.level:
                    current = block.title
                key = str(block.chapter) if not block.level else f"{page}-{index}"
                pdf.bookmarkPage(key, fit="FitH", top=y + 20)
                pdf.addOutlineEntry(block.title, key, level=block.level)
            y -= block.height
            block.item.drawOn(pdf, LEFT, y)
        footer(pdf, page, count)
    pdf.save()
    print(f"{TARGET.relative_to(ROOT)}: {len(entries)} chapters, {count} pages")


if __name__ == "__main__":
    main()
