#!/usr/bin/env python3
"""Export this plan to Word with only the Python standard library.

On Linux, libcairo plus Noto Sans CJK SC generates the two optional PNG figures.
Run: python3 docs/tools/export_plan.py
This helper is for documentation, not a dependency of the planned C++ product.
"""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from xml.sax.saxutils import escape
import ctypes as C
import ctypes.util
import math
import re
import struct
import xml.etree.ElementTree as ET

DOCS = Path(__file__).resolve().parents[1]
SOURCE = DOCS / '毕业设计全流程实施方案.md'
DEST = DOCS / '毕业设计全流程实施方案.docx'
FIGURES = DOCS / 'figures'
FIGURES.mkdir(exist_ok=True)


def make_figures():
    library = ctypes.util.find_library('cairo')
    if not library:
        return
    cairo = C.CDLL(library)
    signatures = {
        'cairo_image_surface_create': ([C.c_int, C.c_int, C.c_int], C.c_void_p),
        'cairo_create': ([C.c_void_p], C.c_void_p),
        'cairo_set_source_rgb': ([C.c_void_p, C.c_double, C.c_double, C.c_double], None),
        'cairo_paint': ([C.c_void_p], None),
        'cairo_rectangle': ([C.c_void_p, C.c_double, C.c_double, C.c_double, C.c_double], None),
        'cairo_fill_preserve': ([C.c_void_p], None),
        'cairo_stroke': ([C.c_void_p], None),
        'cairo_set_line_width': ([C.c_void_p, C.c_double], None),
        'cairo_move_to': ([C.c_void_p, C.c_double, C.c_double], None),
        'cairo_line_to': ([C.c_void_p, C.c_double, C.c_double], None),
        'cairo_close_path': ([C.c_void_p], None),
        'cairo_fill': ([C.c_void_p], None),
        'cairo_select_font_face': ([C.c_void_p, C.c_char_p, C.c_int, C.c_int], None),
        'cairo_set_font_size': ([C.c_void_p, C.c_double], None),
        'cairo_show_text': ([C.c_void_p, C.c_char_p], None),
        'cairo_text_extents': ([C.c_void_p, C.c_char_p, C.POINTER(C.c_double)], None),
        'cairo_surface_write_to_png': ([C.c_void_p, C.c_char_p], C.c_int),
        'cairo_destroy': ([C.c_void_p], None),
        'cairo_surface_destroy': ([C.c_void_p], None),
    }
    for key, (args, restype) in signatures.items():
        fun = getattr(cairo, key)
        fun.argtypes, fun.restype = args, restype

    class Canvas:
        def __init__(self, width, height):
            self.s = cairo.cairo_image_surface_create(0, width, height)
            self.c = cairo.cairo_create(self.s)
            self.width, self.height = width, height
            self.color((1, 1, 1))
            cairo.cairo_paint(self.c)
            cairo.cairo_select_font_face(self.c, b'Noto Sans CJK SC', 0, 0)
        def color(self, value):
            cairo.cairo_set_source_rgb(self.c, *value)
        def text(self, x, y, value, size=24, color=(.12, .18, .28), center=True):
            self.color(color)
            cairo.cairo_set_font_size(self.c, size)
            encoded = value.encode('utf-8')
            ext = (C.c_double * 6)()
            cairo.cairo_text_extents(self.c, encoded, ext)
            start = x - ext[2] / 2 - ext[0] if center else x
            cairo.cairo_move_to(self.c, start, y)
            cairo.cairo_show_text(self.c, encoded)
        def box(self, x, y, width, height, lines, fill=(.93, .96, 1)):
            self.color(fill)
            cairo.cairo_rectangle(self.c, x, y, width, height)
            cairo.cairo_fill_preserve(self.c)
            self.color((.25, .39, .58))
            cairo.cairo_set_line_width(self.c, 2)
            cairo.cairo_stroke(self.c)
            for i, line in enumerate(lines):
                self.text(x+width/2, y+height/2 + (i-(len(lines)-1)/2)*34+9, line)
        def arrow(self, points, label=None, label_xy=None, color=(.28, .39, .53)):
            self.color(color)
            cairo.cairo_set_line_width(self.c, 3)
            cairo.cairo_move_to(self.c, *points[0])
            for point in points[1:]:
                cairo.cairo_line_to(self.c, *point)
            cairo.cairo_stroke(self.c)
            a, b = points[-2:]
            angle = math.atan2(b[1]-a[1], b[0]-a[0])
            cairo.cairo_move_to(self.c, *b)
            for delta in [-.45, .45]:
                cairo.cairo_line_to(self.c, b[0]-16*math.cos(angle+delta), b[1]-16*math.sin(angle+delta))
            cairo.cairo_close_path(self.c)
            cairo.cairo_fill(self.c)
            if label:
                self.text(*label_xy, label, size=21)
        def save(self, path):
            result = cairo.cairo_surface_write_to_png(self.s, str(path).encode())
            cairo.cairo_destroy(self.c)
            cairo.cairo_surface_destroy(self.s)
            if result:
                raise RuntimeError('Cannot write figure: '+str(path))

    c = Canvas(1700, 1060)
    c.text(850, 65, '系统总体架构', 40)
    c.text(850, 110, '独立客户端 · 权威设备服务端 · 可重复仿真', 24)
    c.box(60, 210, 380, 130, ['Qt管理客户端', '监控 / 配方 / 任务 / 查询'])
    c.box(60, 470, 380, 110, ['客户端SQLite', '连接配置 / 缓存 / 游标'])
    c.box(650, 210, 510, 190, ['C++设备服务端', '认证 / 权限 / 幂等 / 状态机', '事件推送 / 恢复 / 统计'])
    c.box(1290, 220, 350, 170, ['服务端SQLite', '任务 / 报警 / 生产', '命令结果 / 审计 / 事件'])
    c.box(670, 530, 470, 100, ['IRobotAdapter统一接口'])
    c.box(570, 775, 350, 125, ['多机器人仿真模块', '本课题主要验证实现'])
    c.box(1060, 775, 350, 125, ['真实机器人适配', '后续扩展'])
    c.box(60, 775, 350, 125, ['场景 / 性能测试模块', '预设数据 / 故障注入'])
    c.arrow([(440, 260), (650, 260)])
    c.arrow([(650, 350), (440, 350), (440, 310)])
    c.text(540, 170, 'gRPC + TLS', 24)
    c.text(535, 210, '一元RPC / 服务端流', 21)
    c.arrow([(250, 340), (250, 470)])
    c.arrow([(1160, 300), (1290, 300)])
    c.arrow([(905, 400), (905, 530)])
    c.arrow([(800, 630), (800, 715), (745, 715), (745, 775)])
    c.arrow([(1010, 630), (1010, 715), (1235, 715), (1235, 775)])
    c.arrow([(410, 835), (570, 835)])
    c.arrow([(235, 775), (235, 685), (540, 685), (540, 385), (650, 385)])
    c.text(850, 995, '业务状态和产量以服务端持久化结果为准；客户端通过RPC与订阅同步', 24)
    c.save(FIGURES/'系统架构图.png')

    c = Canvas(1700, 1020)
    c.text(850, 65, '任务状态与关键转换', 40)
    c.text(850, 110, '连接离线不等于任务失败；终态任务不原地重启', 24)
    c.box(60, 260, 300, 120, ['QUEUED', '待执行'])
    c.box(660, 260, 330, 120, ['RUNNING', '执行中'])
    c.box(1300, 260, 330, 120, ['COMPLETED', '已完成'], (.9, .97, .93))
    c.box(660, 570, 330, 120, ['PAUSED', '已暂停'], (1, .96, .87))
    c.box(60, 790, 330, 120, ['CANCELED', '已取消'], (.96, .94, .94))
    c.box(1300, 790, 330, 120, ['FAILED', '异常终止'], (1, .92, .92))
    c.arrow([(360, 310), (660, 310)], '启动校验通过', (510, 285))
    c.arrow([(990, 310), (1300, 310)], '所有启用侧完成', (1140, 285))
    c.arrow([(750, 380), (750, 570)])
    c.text(565, 455, '用户暂停 / 阻断报警', 22)
    c.text(565, 490, '服务端重启恢复', 22)
    c.arrow([(920, 570), (920, 380)], '明确继续', (1065, 455))
    c.text(1065, 490, '且前置条件满足', 22)
    c.arrow([(210, 380), (210, 790)], '取消', (275, 610))
    c.arrow([(660, 630), (510, 630), (510, 850), (390, 850)], '取消', (365, 715))
    c.arrow([(660, 350), (440, 350), (440, 800), (390, 800)])
    c.arrow([(990, 630), (1130, 630), (1130, 850), (1300, 850)], '不可恢复错误', (1420, 610))
    c.arrow([(990, 350), (1210, 350), (1210, 805), (1300, 805)])
    c.text(850, 980, '取消与失败保留实际产量；已提交指令可按request_id核对与幂等重试', 24)
    c.save(FIGURES/'任务状态图.png')


def clean(value):
    value = re.sub(r'`([^`]+)`', r'\1', value)
    value = re.sub(r'\*\*([^*]+)\*\*', r'\1', value)
    value = re.sub(r'\[([^]]+)\]\([^)]+\)', r'\1', value)
    return value


def run(value, bold=False, mono=False):
    properties = ''
    if bold:
        properties += '<w:b/>'
    if mono:
        properties += '<w:rFonts w:ascii="Consolas" w:hAnsi="Consolas" w:eastAsia="等线"/>'
    return '<w:r>' + ('<w:rPr>'+properties+'</w:rPr>' if properties else '') + '<w:t xml:space="preserve">'+escape(value)+'</w:t></w:r>'


def para(value='', style=None, keep=False):
    props = ('<w:pStyle w:val="'+style+'"/>' if style else '')
    if keep:
        props += '<w:keepNext/>'
    return '<w:p>'+('<w:pPr>'+props+'</w:pPr>' if props else '')+run(clean(value))+'</w:p>'


def table(rows):
    size = len(rows[0])
    weights = [1.0] * size
    if size >= 3:
        weights[0] = .8
        if size == 4:
            weights = [.75, 1.7, 2.1, 1.15]
        if size == 5:
            weights = [.65, .8, 1.9, 1.5, 1.25]
    widths = [int(9600*w/sum(weights)) for w in weights]
    result = ['<w:tbl><w:tblPr><w:tblStyle w:val="PlanTable"/><w:tblW w:w="9600" w:type="dxa"/><w:tblLayout w:type="fixed"/></w:tblPr><w:tblGrid>']
    result += ['<w:gridCol w:w="'+str(w)+'"/>' for w in widths]
    result.append('</w:tblGrid>')
    for n, row in enumerate(rows):
        result.append('<w:tr><w:trPr><w:cantSplit/>'+('<w:tblHeader/>' if n == 0 else '')+'</w:trPr>')
        for j, cell in enumerate(row):
            shade = '<w:shd w:fill="DCE6F1"/>' if n == 0 else ('<w:shd w:fill="F4F7FA"/>' if n % 2 == 0 else '')
            result.append('<w:tc><w:tcPr><w:tcW w:w="'+str(widths[j])+'" w:type="dxa"/><w:vAlign w:val="center"/>'+shade+'</w:tcPr><w:p><w:pPr><w:pStyle w:val="TableText"/></w:pPr>'+run(clean(cell), bold=n == 0)+'</w:p></w:tc>')
        result.append('</w:tr>')
    result.append('</w:tbl>')
    result.append(para())
    return ''.join(result)


def inline_picture(rel_id, picture_id, width, height, name):
    cx = 6000000
    cy = int(cx * height / width)
    return f'''<w:p><w:pPr><w:jc w:val="center"/></w:pPr><w:r><w:drawing>
<wp:inline distT="0" distB="0" distL="0" distR="0"><wp:extent cx="{cx}" cy="{cy}"/><wp:docPr id="{picture_id}" name="{name}"/>
<a:graphic><a:graphicData uri="http://schemas.openxmlformats.org/drawingml/2006/picture"><pic:pic><pic:nvPicPr><pic:cNvPr id="{picture_id}" name="{name}"/><pic:cNvPicPr/></pic:nvPicPr>
<pic:blipFill><a:blip r:embed="{rel_id}"/><a:stretch><a:fillRect/></a:stretch></pic:blipFill>
<pic:spPr><a:xfrm><a:off x="0" y="0"/><a:ext cx="{cx}" cy="{cy}"/></a:xfrm><a:prstGeom prst="rect"><a:avLst/></a:prstGeom></pic:spPr></pic:pic></a:graphicData></a:graphic></wp:inline></w:drawing></w:r></w:p>'''


def export():
    make_figures()
    lines = SOURCE.read_text(encoding='utf-8').splitlines()
    body = []
    assets = []
    i = 0
    diagram_index = 0
    while i < len(lines):
        line = lines[i]
        if not line.strip():
            i += 1
            continue
        if line.startswith('```'):
            kind = line[3:].strip()
            block = []
            i += 1
            while i < len(lines) and not lines[i].startswith('```'):
                block.append(lines[i])
                i += 1
            if kind == 'mermaid':
                diagram_index += 1
                filename = ['系统架构图.png', '任务状态图.png'][diagram_index-1]
                path = FIGURES / filename
                if path.exists():
                    image_id = len(assets) + 1
                    rel_id = 'rIdImage'+str(image_id)
                    data = path.read_bytes()
                    width, height = struct.unpack('>II', data[16:24])
                    body.append(inline_picture(rel_id, image_id, width, height, filename))
                    body.append(para('图'+str(image_id)+' '+filename[:-4], 'Caption'))
                    assets.append((rel_id, filename, data))
                else:
                    body += [para(x, 'Code') for x in block]
            else:
                body += [para(x, 'Code') for x in block]
            i += 1
            continue
        if line.startswith('|'):
            rows = []
            while i < len(lines) and lines[i].startswith('|'):
                row = [x.strip() for x in lines[i].strip().strip('|').split('|')]
                if not all(re.fullmatch(r':?-+:?', x) for x in row):
                    rows.append(row)
                i += 1
            if rows:
                if not all(len(row) == len(rows[0]) for row in rows):
                    raise ValueError('Malformed table')
                body.append(table(rows))
            continue
        if line.startswith('# '):
            body.append(para(line[2:], 'Title' if i == 0 else 'Heading1'))
        elif line.startswith('## '):
            if line == '## 目录':
                body.append('<w:p><w:r><w:br w:type="page"/></w:r></w:p>')
            body.append(para(line[3:], 'Subtitle' if '全流程实施方案与分阶段验收计划' in line else 'Heading2'))
        elif line.startswith('### '):
            body.append(para(line[4:], 'Heading3'))
        elif line.startswith('- [ ] '):
            body.append(para('□ '+line[6:], 'ListText'))
        elif line.startswith('- '):
            body.append(para('• '+line[2:], 'ListText'))
        elif re.match(r'^\d+\. ', line):
            body.append(para(line, 'ListText'))
        else:
            body.append(para(line))
        i += 1

    sect = '''<w:sectPr><w:headerReference w:type="default" r:id="rIdHeader"/><w:footerReference w:type="default" r:id="rIdFooter"/><w:pgSz w:w="11906" w:h="16838"/><w:pgMar w:top="1134" w:right="1134" w:bottom="1134" w:left="1134" w:header="567" w:footer="567"/></w:sectPr>'''
    document = '''<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships" xmlns:wp="http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing" xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main" xmlns:pic="http://schemas.openxmlformats.org/drawingml/2006/picture"><w:body>'''+''.join(body)+sect+'</w:body></w:document>'
    styles = '''<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<w:styles xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main">
<w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii="Calibri" w:hAnsi="Calibri" w:eastAsia="宋体"/><w:sz w:val="21"/><w:lang w:val="zh-CN" w:eastAsia="zh-CN"/></w:rPr></w:rPrDefault><w:pPrDefault><w:pPr><w:spacing w:after="90" w:line="300" w:lineRule="auto"/><w:widowControl/></w:pPr></w:pPrDefault></w:docDefaults>
<w:style w:type="paragraph" w:default="1" w:styleId="Normal"><w:name w:val="Normal"/><w:qFormat/></w:style>
<w:style w:type="paragraph" w:styleId="Title"><w:name w:val="Title"/><w:basedOn w:val="Normal"/><w:qFormat/><w:pPr><w:spacing w:before="900" w:after="360"/><w:jc w:val="center"/><w:keepNext/></w:pPr><w:rPr><w:rFonts w:eastAsia="黑体"/><w:b/><w:color w:val="17365D"/><w:sz w:val="40"/></w:rPr></w:style>
<w:style w:type="paragraph" w:styleId="Subtitle"><w:name w:val="Subtitle"/><w:basedOn w:val="Normal"/><w:pPr><w:jc w:val="center"/><w:spacing w:after="360"/></w:pPr><w:rPr><w:sz w:val="30"/><w:color w:val="4F6B88"/></w:rPr></w:style>
<w:style w:type="paragraph" w:styleId="Heading1"><w:name w:val="heading 1"/><w:basedOn w:val="Normal"/><w:next w:val="Normal"/><w:qFormat/><w:pPr><w:keepNext/><w:pageBreakBefore/><w:spacing w:before="240" w:after="160"/><w:outlineLvl w:val="0"/></w:pPr><w:rPr><w:rFonts w:eastAsia="黑体"/><w:b/><w:color w:val="17365D"/><w:sz w:val="32"/></w:rPr></w:style>
<w:style w:type="paragraph" w:styleId="Heading2"><w:name w:val="heading 2"/><w:basedOn w:val="Normal"/><w:next w:val="Normal"/><w:qFormat/><w:pPr><w:keepNext/><w:spacing w:before="220" w:after="120"/><w:outlineLvl w:val="1"/></w:pPr><w:rPr><w:rFonts w:eastAsia="黑体"/><w:b/><w:color w:val="244A70"/><w:sz w:val="26"/></w:rPr></w:style>
<w:style w:type="paragraph" w:styleId="Heading3"><w:name w:val="heading 3"/><w:basedOn w:val="Normal"/><w:next w:val="Normal"/><w:qFormat/><w:pPr><w:keepNext/><w:spacing w:before="180" w:after="100"/><w:outlineLvl w:val="2"/></w:pPr><w:rPr><w:rFonts w:eastAsia="黑体"/><w:b/><w:sz w:val="23"/></w:rPr></w:style>
<w:style w:type="paragraph" w:styleId="ListText"><w:name w:val="List Text"/><w:basedOn w:val="Normal"/><w:pPr><w:spacing w:after="70"/><w:ind w:left="180"/></w:pPr></w:style>
<w:style w:type="paragraph" w:styleId="Code"><w:name w:val="Code"/><w:basedOn w:val="Normal"/><w:pPr><w:spacing w:after="0" w:line="260"/><w:shd w:fill="F3F5F7"/><w:ind w:left="120"/></w:pPr><w:rPr><w:rFonts w:ascii="Consolas" w:hAnsi="Consolas" w:eastAsia="等线"/><w:sz w:val="17"/></w:rPr></w:style>
<w:style w:type="paragraph" w:styleId="TableText"><w:name w:val="Table Text"/><w:basedOn w:val="Normal"/><w:pPr><w:spacing w:after="45" w:line="270"/></w:pPr><w:rPr><w:sz w:val="18"/></w:rPr></w:style>
<w:style w:type="paragraph" w:styleId="Caption"><w:name w:val="caption"/><w:basedOn w:val="Normal"/><w:pPr><w:jc w:val="center"/><w:spacing w:after="160"/></w:pPr><w:rPr><w:color w:val="4F6B88"/><w:sz w:val="19"/></w:rPr></w:style>
<w:style w:type="table" w:styleId="PlanTable"><w:name w:val="Plan Table"/><w:tblPr><w:tblBorders><w:top w:val="single" w:sz="4" w:color="B6C6D6"/><w:left w:val="single" w:sz="4" w:color="B6C6D6"/><w:bottom w:val="single" w:sz="4" w:color="B6C6D6"/><w:right w:val="single" w:sz="4" w:color="B6C6D6"/><w:insideH w:val="single" w:sz="4" w:color="D6E0EA"/><w:insideV w:val="single" w:sz="4" w:color="D6E0EA"/></w:tblBorders><w:tblCellMar><w:top w:w="65" w:type="dxa"/><w:left w:w="90" w:type="dxa"/><w:bottom w:w="65" w:type="dxa"/><w:right w:w="90" w:type="dxa"/></w:tblCellMar></w:tblPr></w:style>
</w:styles>'''
    package_rels = '''<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="word/document.xml"/><Relationship Id="rId2" Type="http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties" Target="docProps/core.xml"/></Relationships>'''
    rels = ['<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">']
    for rid, kind, name in [('rIdStyles','styles','styles.xml'), ('rIdSettings','settings','settings.xml'), ('rIdHeader','header','header1.xml'), ('rIdFooter','footer','footer1.xml')]:
        rels.append(f'<Relationship Id="{rid}" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/{kind}" Target="{name}"/>')
    for rid, name, data in assets:
        rels.append(f'<Relationship Id="{rid}" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/image" Target="media/{name}"/>')
    rels.append('</Relationships>')
    types = '''<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/><Default Extension="png" ContentType="image/png"/>'''
    for part, typ in [('document','document.main'),('styles','styles'),('settings','settings'),('header1','header'),('footer1','footer')]:
        types += f'<Override PartName="/word/{part}.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.{typ}+xml"/>'
    types += '<Override PartName="/docProps/core.xml" ContentType="application/vnd.openxmlformats-package.core-properties+xml"/></Types>'
    core = '''<cp:coreProperties xmlns:cp="http://schemas.openxmlformats.org/package/2006/metadata/core-properties" xmlns:dc="http://purl.org/dc/elements/1.1/" xmlns:dcterms="http://purl.org/dc/terms/" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance"><dc:title>毕业设计全流程实施方案</dc:title><dc:subject>基于gRPC的码垛机器人监控与远程任务管理系统设计与实现</dc:subject><dc:creator>毕业设计方案文档</dc:creator><cp:revision>1</cp:revision><dcterms:created xsi:type="dcterms:W3CDTF">2026-12-01T00:00:00Z</dcterms:created></cp:coreProperties>'''
    header = '<w:hdr xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"><w:p><w:pPr><w:jc w:val="right"/></w:pPr><w:r><w:rPr><w:color w:val="60758B"/><w:sz w:val="16"/></w:rPr><w:t>基于gRPC的码垛机器人监控与远程任务管理系统 · 全流程实施方案 V1.0</w:t></w:r></w:p></w:hdr>'
    footer = '<w:ftr xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"><w:p><w:pPr><w:jc w:val="center"/></w:pPr><w:r><w:t>第 </w:t></w:r><w:fldSimple w:instr="PAGE"><w:r><w:t>1</w:t></w:r></w:fldSimple><w:r><w:t> 页</w:t></w:r></w:p></w:ftr>'
    parts = {'[Content_Types].xml': types, '_rels/.rels': package_rels, 'word/document.xml': document, 'word/styles.xml': styles, 'word/_rels/document.xml.rels': ''.join(rels), 'word/settings.xml': '<w:settings xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"><w:compat/></w:settings>', 'word/header1.xml': header, 'word/footer1.xml': footer, 'docProps/core.xml': core}
    for name, value in parts.items():
        ET.fromstring(value)
    with ZipFile(DEST, 'w', ZIP_DEFLATED) as z:
        for name, value in parts.items():
            z.writestr(name, value.encode('utf-8'))
        for rid, name, data in assets:
            z.writestr('word/media/'+name, data)
    with ZipFile(DEST) as z:
        assert z.testzip() is None
    print('Created:', DEST)
    print('Embedded figures:', len(assets))

if __name__ == '__main__':
    export()
