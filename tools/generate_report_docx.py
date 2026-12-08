#!/usr/bin/env python3
"""
Pure-Python OOXML (.docx) generator for the project architecture & implementation report:
  docs/Bao_Cao_Kien_Truc_va_Phuong_An_Thuc_Hien.docx
Uses only Python standard library (zero external dependencies).
"""

from __future__ import annotations

import os
import zipfile
import xml.etree.ElementTree as ET
from xml.sax.saxutils import escape

W_NS = "http://schemas.openxmlformats.org/wordprocessingml/2006/main"
R_NS = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"

TOTAL_CONTENT_WIDTH_TWIPS = 9355  # A4 (11906) - Left (1417) - Right (1134)


class DocxBuilder:
    def __init__(self) -> None:
        self.body_parts: list[str] = []
        self.para_count = 0
        self.table_count = 0

    def _run(
        self,
        text: str,
        *,
        bold: bool = False,
        italic: bool = False,
        color: str | None = None,
        size_half_pt: int | None = None,
        font: str | None = None,
    ) -> str:
        rpr_parts: list[str] = []
        if font:
            rpr_parts.append(
                f'<w:rFonts w:ascii="{font}" w:hAnsi="{font}" w:cs="{font}"/>'
            )
        if bold:
            rpr_parts.append("<w:b/>")
        if italic:
            rpr_parts.append("<w:i/>")
        if color:
            rpr_parts.append(f'<w:color w:val="{color}"/>')
        if size_half_pt is not None:
            rpr_parts.append(f'<w:sz w:val="{size_half_pt}"/><w:szCs w:val="{size_half_pt}"/>')

        rpr = f"<w:rPr>{''.join(rpr_parts)}</w:rPr>" if rpr_parts else ""
        lines = text.split("\n")
        inner = "<w:br/>".join(f'<w:t xml:space="preserve">{escape(line)}</w:t>' for line in lines)
        return f"<w:r>{rpr}{inner}</w:r>"

    def add_paragraph(
        self,
        runs: list[tuple[str, dict]] | str,
        *,
        style: str | None = None,
        align: str | None = None,
        space_before: int | None = None,
        space_after: int | None = None,
        keep_next: bool = False,
        shading: str | None = None,
        border_bottom: str | None = None,
        border_left: str | None = None,
        indent_left: int | None = None,
        num_id: int | None = None,
    ) -> None:
        ppr: list[str] = []
        if style:
            ppr.append(f'<w:pStyle w:val="{style}"/>')
        if keep_next:
            ppr.append("<w:keepNext/>")
        if num_id is not None:
            ppr.append(f'<w:numPr><w:ilvl w:val="0"/><w:numId w:val="{num_id}"/></w:numPr>')
        if border_bottom or border_left:
            bdr_parts = []
            if border_bottom:
                bdr_parts.append(f'<w:bottom w:val="single" w:sz="12" w:space="4" w:color="{border_bottom}"/>')
            if border_left:
                bdr_parts.append(f'<w:left w:val="single" w:sz="24" w:space="8" w:color="{border_left}"/>')
            ppr.append(f"<w:pBdr>{''.join(bdr_parts)}</w:pBdr>")
        if shading:
            ppr.append(f'<w:shd w:val="clear" w:color="auto" w:fill="{shading}"/>')
        if space_before is not None or space_after is not None:
            sb = f' w:before="{space_before}"' if space_before is not None else ""
            sa = f' w:after="{space_after}"' if space_after is not None else ""
            ppr.append(f"<w:spacing{sb}{sa}/>")
        if indent_left is not None:
            ppr.append(f'<w:ind w:left="{indent_left}"/>')
        if align:
            ppr.append(f'<w:jc w:val="{align}"/>')

        ppr_xml = f"<w:pPr>{''.join(ppr)}</w:pPr>" if ppr else ""
        if isinstance(runs, str):
            runs_xml = self._run(runs)
        else:
            runs_xml = "".join(self._run(t, **kw) for t, kw in runs)
        self.body_parts.append(f"<w:p>{ppr_xml}{runs_xml}</w:p>")
        self.para_count += 1

    def add_h1(self, text: str) -> None:
        self.add_paragraph(
            [(text, {"bold": True, "color": "1B365D", "size_half_pt": 28})],
            style="Heading1",
            keep_next=True,
            space_before=260,
            space_after=100,
            border_bottom="2C5282",
        )

    def add_h2(self, text: str) -> None:
        self.add_paragraph(
            [(text, {"bold": True, "color": "2C5282", "size_half_pt": 24})],
            style="Heading2",
            keep_next=True,
            space_before=180,
            space_after=70,
        )

    def add_h3(self, text: str) -> None:
        self.add_paragraph(
            [(text, {"bold": True, "color": "1E40AF", "size_half_pt": 22})],
            style="Heading3",
            keep_next=True,
            space_before=120,
            space_after=50,
        )

    def add_bullet(self, runs: list[tuple[str, dict]] | str) -> None:
        self.add_paragraph(runs, num_id=1, space_before=20, space_after=45)

    def add_callout(self, title: str, body: str, *, fill: str = "EFF6FF", accent: str = "2563EB") -> None:
        self.add_paragraph(
            [
                (f"{title}: ", {"bold": True, "color": "1E3A8A", "size_half_pt": 21}),
                (body, {"color": "1E293B", "size_half_pt": 21}),
            ],
            shading=fill,
            border_left=accent,
            indent_left=180,
            space_before=90,
            space_after=110,
        )

    def add_code_block(self, code: str) -> None:
        self.add_paragraph(
            [(code, {"font": "Consolas", "size_half_pt": 18, "color": "0F172A"})],
            shading="F1F5F9",
            border_left="64748B",
            indent_left=140,
            space_before=60,
            space_after=100,
        )

    def add_table(
        self,
        headers: list[str] | None,
        rows: list[list[str | list[tuple[str, dict]]]],
        col_widths: list[int],
        *,
        header_bg: str = "1B365D",
        zebra_bg: str = "F8FAFC",
        border_color: str = "CBD5E1",
        cell_bgs: list[list[str | None]] | None = None,
        align_cells: str = "left",
        font_size_half_pt: int = 20,
    ) -> None:
        grid_cols = "".join(f'<w:gridCol w:w="{w}"/>' for w in col_widths)
        tbl_pr = (
            "<w:tblPr>"
            f'<w:tblW w:w="{sum(col_widths)}" w:type="dxa"/>'
            "<w:tblBorders>"
            f'<w:top w:val="single" w:sz="6" w:space="0" w:color="{border_color}"/>'
            f'<w:left w:val="single" w:sz="6" w:space="0" w:color="{border_color}"/>'
            f'<w:bottom w:val="single" w:sz="6" w:space="0" w:color="{border_color}"/>'
            f'<w:right w:val="single" w:sz="6" w:space="0" w:color="{border_color}"/>'
            f'<w:insideH w:val="single" w:sz="4" w:space="0" w:color="{border_color}"/>'
            f'<w:insideV w:val="single" w:sz="4" w:space="0" w:color="{border_color}"/>'
            "</w:tblBorders>"
            '<w:tblLayout w:type="fixed"/>'
            "<w:tblCellMar>"
            '<w:top w:w="80" w:type="dxa"/><w:left w:w="110" w:type="dxa"/>'
            '<w:bottom w:w="80" w:type="dxa"/><w:right w:w="110" w:type="dxa"/>'
            "</w:tblCellMar>"
            "</w:tblPr>"
        )

        tr_xml_list: list[str] = []

        if headers is not None:
            tcs = []
            for idx, h in enumerate(headers):
                r_xml = self._run(h, bold=True, color="FFFFFF", size_half_pt=font_size_half_pt)
                tcs.append(
                    "<w:tc><w:tcPr>"
                    f'<w:tcW w:w="{col_widths[idx]}" w:type="dxa"/>'
                    f'<w:shd w:val="clear" w:color="auto" w:fill="{header_bg}"/>'
                    '<w:vAlign w:val="center"/>'
                    "</w:tcPr>"
                    f'<w:p><w:pPr><w:spacing w:before="20" w:after="20"/><w:jc w:val="{align_cells}"/></w:pPr>{r_xml}</w:p>'
                    "</w:tc>"
                )
            tr_xml_list.append(f"<w:tr><w:trPr><w:cantSplit/><w:tblHeader/></w:trPr>{''.join(tcs)}</w:tr>")

        for r_idx, row in enumerate(rows):
            tcs = []
            default_bg = zebra_bg if (r_idx % 2 == 1) else "FFFFFF"
            for c_idx, cell in enumerate(row):
                bg = default_bg
                if cell_bgs is not None and r_idx < len(cell_bgs) and c_idx < len(cell_bgs[r_idx]):
                    if cell_bgs[r_idx][c_idx]:
                        bg = cell_bgs[r_idx][c_idx]  # type: ignore[assignment]
                if isinstance(cell, str):
                    r_xml = self._run(cell, size_half_pt=font_size_half_pt, color="0F172A")
                else:
                    parts = []
                    for txt, kw in cell:
                        kw_copy = dict(kw)
                        kw_copy.setdefault("size_half_pt", font_size_half_pt)
                        kw_copy.setdefault("color", "0F172A")
                        parts.append(self._run(txt, **kw_copy))
                    r_xml = "".join(parts)
                tcs.append(
                    "<w:tc><w:tcPr>"
                    f'<w:tcW w:w="{col_widths[c_idx]}" w:type="dxa"/>'
                    f'<w:shd w:val="clear" w:color="auto" w:fill="{bg}"/>'
                    '<w:vAlign w:val="center"/>'
                    "</w:tcPr>"
                    f'<w:p><w:pPr><w:spacing w:before="20" w:after="20"/><w:jc w:val="{align_cells}"/></w:pPr>{r_xml}</w:p>'
                    "</w:tc>"
                )
            tr_xml_list.append(f"<w:tr><w:trPr><w:cantSplit/></w:trPr>{''.join(tcs)}</w:tr>")

        self.body_parts.append(f"<w:tbl>{tbl_pr}<w:tblGrid>{grid_cols}</w:tblGrid>{''.join(tr_xml_list)}</w:tbl>")
        self.table_count += 1
        self.add_paragraph("", space_before=0, space_after=60)

    def build_document_xml(self) -> str:
        sect_pr = (
            "<w:sectPr>"
            '<w:headerReference w:type="default" r:id="rId2"/>'
            '<w:footerReference w:type="default" r:id="rId3"/>'
            '<w:pgSz w:w="11906" w:h="16838"/>'
            '<w:pgMar w:top="1134" w:right="1134" w:bottom="1134" w:left="1417" w:header="680" w:footer="680" w:gutter="0"/>'
            "</w:sectPr>"
        )
        return (
            '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
            f'<w:document xmlns:w="{W_NS}" xmlns:r="{R_NS}">'
            f"<w:body>{''.join(self.body_parts)}{sect_pr}</w:body>"
            "</w:document>"
        )


def build_styles_xml() -> str:
    return (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        f'<w:styles xmlns:w="{W_NS}">'
        "<w:docDefaults>"
        "<w:rPrDefault><w:rPr>"
        '<w:rFonts w:ascii="Times New Roman" w:hAnsi="Times New Roman" w:cs="Times New Roman"/>'
        '<w:sz w:val="23"/><w:szCs w:val="23"/>'
        '<w:color w:val="1E293B"/>'
        "</w:rPr></w:rPrDefault>"
        "<w:pPrDefault><w:pPr>"
        '<w:spacing w:before="0" w:after="90" w:line="276" w:lineRule="auto"/>'
        "</w:pPr></w:pPrDefault>"
        "</w:docDefaults>"
        '<w:style w:type="paragraph" w:default="1" w:styleId="Normal">'
        '<w:name w:val="Normal"/>'
        "</w:style>"
        '<w:style w:type="paragraph" w:styleId="Heading1">'
        '<w:name w:val="heading 1"/><w:basedOn w:val="Normal"/><w:next w:val="Normal"/>'
        "<w:pPr><w:keepNext/><w:outlineLvl w:val=\"0\"/></w:pPr>"
        '<w:rPr><w:b/><w:color w:val="1B365D"/><w:sz w:val="28"/><w:szCs w:val="28"/></w:rPr>'
        "</w:style>"
        '<w:style w:type="paragraph" w:styleId="Heading2">'
        '<w:name w:val="heading 2"/><w:basedOn w:val="Normal"/><w:next w:val="Normal"/>'
        "<w:pPr><w:keepNext/><w:outlineLvl w:val=\"1\"/></w:pPr>"
        '<w:rPr><w:b/><w:color w:val="2C5282"/><w:sz w:val="24"/><w:szCs w:val="24"/></w:rPr>'
        "</w:style>"
        '<w:style w:type="paragraph" w:styleId="Heading3">'
        '<w:name w:val="heading 3"/><w:basedOn w:val="Normal"/><w:next w:val="Normal"/>'
        "<w:pPr><w:keepNext/><w:outlineLvl w:val=\"2\"/></w:pPr>"
        '<w:rPr><w:b/><w:color w:val="1E40AF"/><w:sz w:val="22"/><w:szCs w:val="22"/></w:rPr>'
        "</w:style>"
        "</w:styles>"
    )


def build_numbering_xml() -> str:
    return (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        f'<w:numbering xmlns:w="{W_NS}">'
        '<w:abstractNum w:abstractNumId="0">'
        '<w:multiLevelType w:val="singleLevel"/>'
        '<w:lvl w:ilvl="0">'
        '<w:start w:val="1"/>'
        '<w:numFmt w:val="bullet"/>'
        '<w:lvlText w:val="•"/>'
        '<w:lvlJc w:val="left"/>'
        '<w:pPr><w:ind w:left="420" w:hanging="240"/></w:pPr>'
        '<w:rPr><w:rFonts w:ascii="Times New Roman" w:hAnsi="Times New Roman" w:cs="Times New Roman"/></w:rPr>'
        "</w:lvl>"
        "</w:abstractNum>"
        '<w:num w:numId="1"><w:abstractNumId w:val="0"/></w:num>'
        "</w:numbering>"
    )


def build_header_xml() -> str:
    return (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        f'<w:hdr xmlns:w="{W_NS}">'
        "<w:p><w:pPr>"
        '<w:pBdr><w:bottom w:val="single" w:sz="4" w:space="4" w:color="CBD5E1"/></w:pBdr>'
        '<w:jc w:val="right"/></w:pPr>'
        "<w:r><w:rPr><w:i/><w:color w:val=\"64748B\"/><w:sz w:val=\"18\"/><w:szCs w:val=\"18\"/></w:rPr>"
        '<w:t xml:space="preserve">Đồ án cuối kỳ GTMT&amp;TNDL — Kiến trúc hệ thống BLE → UART Frame Protocol</w:t></w:r>'
        "</w:p></w:hdr>"
    )


def build_footer_xml() -> str:
    return (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        f'<w:ftr xmlns:w="{W_NS}">'
        "<w:p><w:pPr>"
        '<w:pBdr><w:top w:val="single" w:sz="4" w:space="4" w:color="CBD5E1"/></w:pBdr>'
        '<w:jc w:val="center"/></w:pPr>'
        '<w:r><w:rPr><w:color w:val="64748B"/><w:sz w:val="18"/><w:szCs w:val="18"/></w:rPr><w:t xml:space="preserve">Trang </w:t></w:r>'
        '<w:r><w:fldChar w:fldCharType="begin"/></w:r>'
        '<w:r><w:instrText xml:space="preserve"> PAGE </w:instrText></w:r>'
        '<w:r><w:fldChar w:fldCharType="separate"/></w:r>'
        '<w:r><w:rPr><w:color w:val="64748B"/><w:sz w:val="18"/><w:szCs w:val="18"/></w:rPr><w:t>1</w:t></w:r>'
        '<w:r><w:fldChar w:fldCharType="end"/></w:r>'
        '<w:r><w:rPr><w:color w:val="64748B"/><w:sz w:val="18"/><w:szCs w:val="18"/></w:rPr><w:t xml:space="preserve"> / </w:t></w:r>'
        '<w:r><w:fldChar w:fldCharType="begin"/></w:r>'
        '<w:r><w:instrText xml:space="preserve"> NUMPAGES </w:instrText></w:r>'
        '<w:r><w:fldChar w:fldCharType="separate"/></w:r>'
        '<w:r><w:rPr><w:color w:val="64748B"/><w:sz w:val="18"/><w:szCs w:val="18"/></w:rPr><w:t>1</w:t></w:r>'
        '<w:r><w:fldChar w:fldCharType="end"/></w:r>'
        "</w:p></w:ftr>"
    )


def build_settings_xml() -> str:
    return (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        f'<w:settings xmlns:w="{W_NS}">'
        '<w:zoom w:percent="100"/>'
        '<w:defaultTabStop w:val="720"/>'
        "</w:settings>"
    )


def build_content_types_xml() -> str:
    return (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
        '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
        '<Default Extension="xml" ContentType="application/xml"/>'
        '<Override PartName="/word/document.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"/>'
        '<Override PartName="/word/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml"/>'
        '<Override PartName="/word/numbering.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml"/>'
        '<Override PartName="/word/settings.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.settings+xml"/>'
        '<Override PartName="/word/header1.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.header+xml"/>'
        '<Override PartName="/word/footer1.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.footer+xml"/>'
        '<Override PartName="/docProps/core.xml" ContentType="application/vnd.openxmlformats-package.core-properties+xml"/>'
        '<Override PartName="/docProps/app.xml" ContentType="application/vnd.openxmlformats-officedocument.extended-properties+xml"/>'
        "</Types>"
    )


def build_root_rels_xml() -> str:
    return (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="word/document.xml"/>'
        '<Relationship Id="rId2" Type="http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties" Target="docProps/core.xml"/>'
        '<Relationship Id="rId3" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/extended-properties" Target="docProps/app.xml"/>'
        "</Relationships>"
    )


def build_doc_rels_xml() -> str:
    return (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles" Target="styles.xml"/>'
        '<Relationship Id="rId2" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/header" Target="header1.xml"/>'
        '<Relationship Id="rId3" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/footer" Target="footer1.xml"/>'
        '<Relationship Id="rId4" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/numbering" Target="numbering.xml"/>'
        '<Relationship Id="rId5" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/settings" Target="settings.xml"/>'
        "</Relationships>"
    )


def build_core_props_xml() -> str:
    return (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<cp:coreProperties xmlns:cp="http://schemas.openxmlformats.org/package/2006/metadata/core-properties" '
        'xmlns:dc="http://purl.org/dc/elements/1.1/" '
        'xmlns:dcterms="http://purl.org/dc/terms/" '
        'xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance">'
        "<dc:title>Tổng quan Kiến trúc Hệ thống và Phương án Thực hiện Đồ án Cuối kỳ</dc:title>"
        "<dc:subject>Giao tiếp máy tính và Truyền nhận dữ liệu (GTMT&amp;TNDL)</dc:subject>"
        "<dc:creator>Nhóm Đồ án Cuối kỳ</dc:creator>"
        "</cp:coreProperties>"
    )


def build_app_props_xml() -> str:
    return (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Properties xmlns="http://schemas.openxmlformats.org/officeDocument/2006/extended-properties">'
        "<Application>Python OOXML Generator</Application>"
        "</Properties>"
    )


def populate_report(doc: DocxBuilder) -> None:
    # Cover Banner
    doc.add_table(
        headers=None,
        rows=[[
            [
                ("ĐỒ ÁN CUỐI KỲ — GIAO TIẾP MÁY TÍNH & TRUYỀN NHẬN DỮ LIỆU\n", {"bold": True, "color": "93C5FD", "size_half_pt": 20}),
                ("TỔNG QUAN KIẾN TRÚC HỆ THỐNG VÀ PHƯƠNG ÁN THỰC HIỆN\n", {"bold": True, "color": "FFFFFF", "size_half_pt": 32}),
                ("Hệ thống điều khiển thiết bị thông minh qua BLE Advertising → ESP32 → UART Frame Protocol (ADI Fig.13) + Interrupt & SRAM Circular Buffer → STM32F103RCT6", {"color": "E2E8F0", "size_half_pt": 21}),
            ]
        ]],
        col_widths=[TOTAL_CONTENT_WIDTH_TWIPS],
        cell_bgs=[["1B365D"]],
        border_color="1B365D",
        align_cells="center",
    )

    # Quick Summary Table
    doc.add_table(
        headers=["Hạng mục", "Phương án đã chốt", "Chi tiết kỹ thuật cốt lõi"],
        rows=[
            ["Thiết bị gửi (App)", "Google Pixel 6 (Android)", "File APK SmartHome_BLE_Remote_Pixel6.apk (signed v2/v3, minSdk 26, targetSdk 34) + hỗ trợ nRF Connect."],
            ["Chặng không dây", "BLE Legacy Advertising (Cách A)", "Manufacturer Data dùng Company ID 0xFFFF, Magic \"SH\", ID nhóm Nhom5 và SEQ chống lặp."],
            ["MCU1 (Cầu nối)", "ESP32 (ESP-IDF v6.1)", "NimBLE Observer/Scanner (filter_duplicates = 0), đóng gói UART Frame, chờ ACK/NACK và retry tối đa 3 lần."],
            ["Chặng có dây", "UART 115200 bps 8N1", "Khung truyền chuẩn Analog Devices Figure 13: 0xAB 0xCD | CMD | DL | DATA | 0xE1 0xE2 | CRC16_H | CRC16_L."],
            ["MCU2 (Điều khiển)", "STM32F103RCT6 (STM32CubeIDE)", "ARM Cortex-M3, 256 KB Flash, 48 KB SRAM. Cấu hình thanh ghi trực tiếp USART2 (0x40004400) trên APB1 36 MHz."],
            ["Cơ chế nhận UART", "RXNE Interrupt + SRAM Circular Buffer", "USART2_IRQHandler ghi vào g_uart2_rx_cb (256 byte tại SRAM 0x2000xxxx) dùng con trỏ volatile pHead và pTail."],
            ["Kịch bản ứng dụng", "Điều khiển thiết bị thông minh", "Relay 1 (PC0/PA8), Relay 2 (PC1/PD2), PWM 1 kHz (PB0 / TIM3_CH3), Servo SG90 50 Hz (PB6 / TIM4_CH1)."],
        ],
        col_widths=[1950, 2650, 4755],
    )

    # Section 1
    doc.add_h1("1. Phân tích yêu cầu đề bài & Mục tiêu thiết kế")
    doc.add_paragraph(
        "Dựa trên yêu cầu đề tài và tài liệu tham chiếu phần cứng đính kèm "
        "(uart-a-hardware-communication-protocol.pdf — Analog Dialogue Vol 54, No 4), "
        "hệ thống được thiết kế để đáp ứng đầy đủ các tiêu chí kỹ thuật từ mức phần cứng thanh ghi đến tầng giao thức ứng dụng:"
    )
    doc.add_bullet([("Truyền không dây bằng BLE Advertising: ", {"bold": True}), ("Điện thoại đóng vai trò BLE Advertiser phát gói quảng bá mang dữ liệu điều khiển; MCU1 (ESP32) thu nhận gói quảng bá rồi chuyển tiếp qua đường dây sang MCU2.", {})])
    doc.add_bullet([("Truyền có dây dùng UART chuẩn Frame Protocol (mức điểm 10): ", {"bold": True}), ("Áp dụng chính xác cấu trúc khung truyền ở Figure 13 (trang 4 tài liệu PDF) gồm Header 2 byte (0xAB 0xCD), Command, Data Length, Data, Trailer 2 byte (0xE1 0xE2) và CRC-16 kiểm tra lỗi.", {})])
    doc.add_bullet([("Ngắt phần cứng & Vùng đệm vòng SRAM (pHead, pTail): ", {"bold": True}), ("Không đọc UART bằng polling chặn CPU; sử dụng ngắt nhận USART2 (RXNEIE) đẩy từng byte vào bộ đệm vòng cấp phát trên SRAM nội của vi điều khiển, vòng lặp chính kiểm tra điều kiện pHead != pTail để rút dữ liệu và giải mã.", {})])
    doc.add_bullet([("Cấu hình UART theo thanh ghi phần cứng (7 bước trang 4–5 PDF): ", {"bold": True}), ("Tra cứu địa chỉ ngoại vi (USART2 = 0x40004400), xác định bus clock (APB1 PCLK1 = 36 MHz), tính toán thanh ghi chia baud (USART2->BRR) và cấu hình thanh ghi điều khiển CR1/CR2/CR3 trực tiếp.", {})])

    # Section 2
    doc.add_h1("2. Tổng quan kiến trúc hệ thống (3 nút – 2 chặng truyền)")
    doc.add_paragraph(
        "Hệ thống gồm 3 khối xử lý độc lập liên kết nối tiếp qua 2 chặng truyền thông không dây và có dây, "
        "kèm kênh phản hồi ACK/NACK hai chiều trên UART để đảm bảo độ tin cậy truyền lệnh:"
    )

    # Visual Architecture Flow Table
    doc.add_table(
        headers=None,
        rows=[
            [
                [
                    ("NÚT 0: GOOGLE PIXEL 6\n", {"bold": True, "color": "1E3A8A", "size_half_pt": 20}),
                    ("App SmartHome BLE (.apk)\n", {"bold": True, "size_half_pt": 19}),
                    ("Phát BLE Advertising (0xFF)\n0xFFFF | \"SH\" | Nhom5 | SEQ | CMD | LEN | PARAMS", {"size_half_pt": 18}),
                ],
                [
                    ("── BLE 2.4 GHz ──▶\n", {"bold": True, "color": "0369A1", "size_half_pt": 19}),
                    ("(Connectionless)", {"italic": True, "color": "475569", "size_half_pt": 18}),
                ],
                [
                    ("NÚT 1: MCU1 — ESP32\n", {"bold": True, "color": "065F46", "size_half_pt": 20}),
                    ("ESP-IDF v6.1 (NimBLE)\n", {"bold": True, "size_half_pt": 19}),
                    ("Scan Adv → Lọc \"SH\" và Nhom5\nChống lặp theo SEQ, đóng frame UART\nChờ ACK / Retry tối đa 3 lần", {"size_half_pt": 18}),
                ],
                [
                    ("══ UART 115200 ══▶\n", {"bold": True, "color": "9A3412", "size_half_pt": 19}),
                    ("◀── ACK / NACK ──", {"bold": True, "color": "B91C1C", "size_half_pt": 18}),
                ],
                [
                    ("NÚT 2: MCU2 — STM32F103RCT6\n", {"bold": True, "color": "7C2D12", "size_half_pt": 20}),
                    ("STM32CubeIDE (CMSIS)\n", {"bold": True, "size_half_pt": 19}),
                    ("USART2_IRQHandler → SRAM CB\nFSM (pHead != pTail) + CRC16\nRelay / PWM 1kHz / Servo 50Hz", {"size_half_pt": 18}),
                ],
            ]
        ],
        col_widths=[2200, 1250, 2250, 1305, 2350],
        cell_bgs=[["DBEAFE", "F8FAFC", "D1FAE5", "FEF3C7", "FFEDD5"]],
        align_cells="center",
    )

    doc.add_h2("2.1 Lý do lựa chọn phương án triển khai")
    doc.add_bullet([("Phần cứng Hướng 1 (ESP32 + STM32F103RCT6): ", {"bold": True}), ("ESP32 đảm nhiệm BLE 4.2/5.0 bằng stack NimBLE nhẹ và ổn định. STM32F103RCT6 (ARM Cortex-M3, 48 KB SRAM) chạy bare-metal không bị RTOS che lớp phần cứng, thuận tiện trình diễn ngắt RXNE và quan sát địa chỉ SRAM (0x2000xxxx) trực tiếp trong Live Expressions của STM32CubeIDE. Cả hai chip dùng mức logic 3.3V nên nối thẳng TX–RX không cần mạch chuyển áp.", {})])
    doc.add_bullet([("Chặng BLE Cách A (Connectionless Advertising): ", {"bold": True}), ("Bám sát yêu cầu đề bài (điện thoại advertise, MCU1 nhận rồi truyền có dây), độ trễ thấp, không tốn bước bắt tay GATT/pair và cho phép quan sát trực tiếp payload hex bằng nRF Connect hoặc app SmartHome BLE.", {})])
    doc.add_bullet([("Ứng dụng Điều khiển thiết bị thông minh: ", {"bold": True}), ("Thể hiện đầy đủ cả điều khiển số (Relay ON/OFF), điều chế độ rộng xung (PWM 0–100%) và điều khiển góc chính xác (Servo 0–180°) kèm phản hồi trạng thái thực tế trong gói ACK.", {})])

    # Section 3
    doc.add_h1("3. Thiết kế phần cứng & Sơ đồ đấu nối chân (Pinout)")
    doc.add_h2("3.1 Bản đồ bộ nhớ & Xung nhịp STM32F103RCT6")
    doc.add_bullet("Bộ nhớ Flash: 256 KB; Bộ nhớ SRAM nội: 48 KB tại dải địa chỉ 0x20000000 – 0x2000BFFF.")
    doc.add_bullet("Xung nhịp hệ thống cấu hình chuẩn: HCLK = 72 MHz (từ HSE 8 MHz × PLL 9), APB2 (PCLK2) = 72 MHz, APB1 (PCLK1) = 36 MHz (PPRE1 = /2 nên clock cho TIM3/TIM4 là 2 × PCLK1 = 72 MHz theo RM0008).")
    doc.add_bullet("Địa chỉ ngoại vi sử dụng: USART2 = 0x40004400 (bus APB1, kênh truyền Frame chính), USART1 = 0x40013800 (bus APB2, xuất log debug 115200 bps).")

    doc.add_h2("3.2 Bảng đấu nối chi tiết giữa ESP32, STM32F103RCT6 và ngoại vi")
    doc.add_table(
        headers=["Chức năng", "Chân ESP32 (MCU1)", "Chân STM32F103RCT6 (MCU2)", "Mức logic & Lưu ý đấu nối"],
        rows=[
            ["UART TX → RX (Gửi lệnh)", "GPIO17 (UART2_TX)", "PA3 (USART2_RX)", "3.3V nối trực tiếp; PA3 cấu hình Input Pull-Up."],
            ["UART RX ← TX (Trả ACK/NACK)", "GPIO16 (UART2_RX)", "PA2 (USART2_TX)", "3.3V nối trực tiếp; PA2 cấu hình AF Push-Pull 50 MHz."],
            ["Mass tham chiếu chung", "GND", "GND", "Bắt buộc nối chung GND giữa ESP32, STM32 và nguồn 5V Servo."],
            ["Debug PC", "USB (UART0)", "ST-Link SWD / PA9 (USART1_TX)", "Xem log monitor ESP32, log USART1 và Live Expressions CubeIDE."],
            ["Thiết bị 1 (Relay 1 / LED0)", "—", "PC0 (Relay 1) + PA8 (LED0)", "PC0 kích mức HIGH (1); PA8 là LED onboard sáng mức LOW (0)."],
            ["Thiết bị 2 (Relay 2 / LED1)", "—", "PC1 (Relay 2) + PD2 (LED1)", "PC1 kích mức HIGH (1); PD2 là LED onboard sáng mức LOW (0)."],
            ["Thiết bị 3 (PWM Dimmer/Quạt)", "—", "PB0 (TIM3_CH3)", "Tần số 1 kHz (PSC=71, ARR=999), duty 0–100% (CCR3 = duty × 10)."],
            ["Thiết bị 4 (Servo SG90)", "—", "PB6 (TIM4_CH1)", "Tần số 50 Hz (PSC=71, ARR=19999, 500–2500 µs). Cấp nguồn 5V riêng."],
        ],
        col_widths=[2200, 1750, 2250, 3155],
    )

    # Section 4
    doc.add_h1("4. Thiết kế giao thức truyền thông chi tiết")
    doc.add_h2("4.1 Chặng không dây: BLE Legacy Advertising (Google Pixel 6 → ESP32)")
    doc.add_paragraph(
        "Ứng dụng Android SmartHome BLE trên Pixel 6 đóng gói dữ liệu vào trường Manufacturer Specific Data (AD Type = 0xFF) "
        "của gói BLE Non-Connectable Advertising (ADV_NONCONN_IND):"
    )
    doc.add_table(
        headers=["Offset", "Trường", "Kích thước", "Giá trị & Vai trò"],
        rows=[
            ["0 .. 1", "Company ID", "2 byte", "0xFFFF (mã thử nghiệm Bluetooth SIG; gửi little-endian FF FF)."],
            ["2 .. 3", "Magic ID", "2 byte", "0x53 0x48 (ký tự ASCII \"SH\" – Smart Home) để ESP32 lọc bỏ các thiết bị BLE lạ xung quanh."],
            ["4 .. 8", "Group ID", "5 byte", "ASCII Nhom5 (4E 68 6F 6D 35). ESP32 chỉ nhận lệnh có ID này."],
            ["9", "SEQ", "1 byte", "Số thứ tự gói (1..255), tự tăng mỗi lần bấm lệnh trên Pixel 6 để ESP32 chỉ xử lý lệnh mới."],
            ["10", "CMD", "1 byte", "Mã lệnh điều khiển (0x01..0x05), dùng thống nhất với tầng UART."],
            ["11", "PARAM_LEN", "1 byte", "Số byte tham số theo sau."],
            ["12 ..", "PARAMS", "PARAM_LEN byte", "Tham số điều khiển theo từng lệnh."],
        ],
        col_widths=[1000, 1600, 1400, 5355],
    )
    doc.add_callout(
        "Xử lý kỹ thuật chống mất/lặp gói trên ESP32 & Pixel 6",
        "Trên ESP32 NimBLE, tham số quét đặt filter_duplicates = 0 và passive = 0 (interval 50 ms, window 30 ms) để controller không lọc bỏ các gói mới có cùng địa chỉ MAC của Pixel 6; "
        "tầng ứng dụng tự lưu bảng (MAC, last_seq) của tối đa 8 thiết bị gần nhất. Trên Pixel 6, khi bấm liên tiếp, app dừng burst cũ và chờ 45 ms trước khi startAdvertising mới nhằm tránh lỗi errorCode = 3 (ADVERTISE_FAILED_ALREADY_STARTED).",
    )

    doc.add_h2("4.2 Chặng có dây: UART Frame Protocol (Analog Devices Figure 13)")
    doc.add_paragraph(
        "Mỗi lệnh hợp lệ sau khi ESP32 tách từ BLE Advertising sẽ được đóng gói thành khung UART theo đúng thứ tự byte tại Figure 13, trang 4 tài liệu PDF (Trailer đặt trước CRC):"
    )
    doc.add_table(
        headers=None,
        rows=[
            [
                [("H1\n", {"bold": True}), ("0xAB (1B)", {"font": "Consolas", "size_half_pt": 18})],
                [("H2\n", {"bold": True}), ("0xCD (1B)", {"font": "Consolas", "size_half_pt": 18})],
                [("CMD\n", {"bold": True}), ("1 byte", {"font": "Consolas", "size_half_pt": 18})],
                [("DL\n", {"bold": True}), ("0..32 (1B)", {"font": "Consolas", "size_half_pt": 18})],
                [("DATA\n", {"bold": True}), ("[SEQ, PARAMS...]", {"font": "Consolas", "size_half_pt": 18})],
                [("T1\n", {"bold": True}), ("0xE1 (1B)", {"font": "Consolas", "size_half_pt": 18})],
                [("T2\n", {"bold": True}), ("0xE2 (1B)", {"font": "Consolas", "size_half_pt": 18})],
                [("CRC_H\n", {"bold": True}), ("CRC16[15:8]", {"font": "Consolas", "size_half_pt": 18})],
                [("CRC_L\n", {"bold": True}), ("CRC16[7:0]", {"font": "Consolas", "size_half_pt": 18})],
            ]
        ],
        col_widths=[900, 900, 820, 960, 1955, 900, 900, 1010, 1010],
        cell_bgs=[["DBEAFE", "DBEAFE", "FEF3C7", "FEF3C7", "DCFCE7", "FCE7F3", "FCE7F3", "EDE9FE", "EDE9FE"]],
        align_cells="center",
    )
    doc.add_bullet([("Thuật toán CRC-16/CCITT-FALSE: ", {"bold": True}), ("Đa thức sinh 0x1021, giá trị khởi tạo 0xFFFF, tính trên toàn bộ (6 + DL) byte từ H1 (0xAB) đến hết T2 (0xE2).", {})])
    doc.add_bullet([("Máy trạng thái FSM 9 trạng thái: ", {"bold": True}), ("WAIT_H1 → WAIT_H2 → CMD → DL → DATA → WAIT_T1 → WAIT_T2 → CRC_H → CRC_L. Nếu ở WAIT_H2 nhận phải 0xAB, FSM giữ nguyên WAIT_H2 để đồng bộ đúng chuỗi 0xAB 0xAB 0xCD. Nếu đang nhận dở quá 50 ms không có byte mới, FSM tự reset về WAIT_H1.", {})])
    doc.add_bullet([("Cơ chế ACK / NACK & Tự động gửi lại: ", {"bold": True}), ("Sau khi gửi Frame, ESP32 chờ phản hồi từ STM32 tối đa 150 ms. Nếu STM32 trả NACK (sai CRC 0x01, sai DL 0x02, sai Trailer 0x03) hoặc quá hạn, ESP32 tự động gửi lại tối đa 3 lần.", {})])

    doc.add_table(
        headers=["Mã CMD", "Tên lệnh", "Hướng", "Payload DATA", "Mô tả tác vụ"],
        rows=[
            ["0x01", "CMD_SET_RELAY", "MCU1 → MCU2", "[SEQ, relay_id (1..2), state (0/1)]", "Bật hoặc tắt Relay 1 / Relay 2 kèm LED báo trạng thái."],
            ["0x02", "CMD_SET_PWM", "MCU1 → MCU2", "[SEQ, ch (1), duty (0..100)]", "Cập nhật độ rộng xung TIM3_CH3 (0–100%)."],
            ["0x03", "CMD_SET_SERVO", "MCU1 → MCU2", "[SEQ, angle (0..180)]", "Xoay Servo SG90 tới góc 0°–180° qua TIM4_CH1."],
            ["0x04", "CMD_ALL_OFF", "MCU1 → MCU2", "[SEQ]", "Tắt cả 2 Relay, PWM = 0%, Servo về 0°."],
            ["0x05", "CMD_GET_STATUS", "MCU1 → MCU2", "[SEQ]", "Truy vấn trạng thái hiện tại của toàn bộ thiết bị."],
            ["0x80", "CMD_ACK", "MCU2 → MCU1", "[acked_seq, 0x00, relay_mask, pwm, servo]", "Xác nhận thực thi thành công kèm trạng thái hiện hành."],
            ["0x81", "CMD_NACK", "MCU2 → MCU1", "[nacked_seq, err_code]", "Báo lỗi Frame (0x01 CRC, 0x02 LEN, 0x03 Trailer, 0x04 CMD, 0x05 Param)."],
        ],
        col_widths=[900, 1600, 1300, 2600, 2955],
    )

    # Section 5
    doc.add_h1("5. Ngắt phần cứng UART (Interrupt) & Vùng đệm vòng SRAM (pHead, pTail)")
    doc.add_h2("5.1 Cấu hình thanh ghi phần cứng USART2 theo 7 bước tài liệu PDF")
    doc.add_paragraph(
        "Trong uart_hw_stm32.c, USART2 (0x40004400) được lập trình trực tiếp bằng thanh ghi CMSIS để đảm bảo tính minh bạch phần cứng:"
    )
    doc.add_code_block(
        "PCLK1 = 36,000,000 Hz  |  Baud = 115,200 bps\n"
        "USART2->BRR = (PCLK1 + baud / 2) / baud = (36,000,000 + 57,600) / 115,200 = 313 (0x0139)\n"
        "  -> Mantissa = 19 (0x13), Fraction = 9 (0x9) => Tốc độ thực = 115,016 bps (sai số ~0.16%)\n"
        "USART2->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;"
    )
    doc.add_paragraph(
        "Trong trình phục vụ ngắt USART2_IRQHandler(), phần mềm đọc thanh ghi USART2->SR trước rồi mới đọc USART2->DR. "
        "Theo Reference Manual RM0008 của STM32F103, trình tự đọc SR → DR giúp xóa đồng thời cờ RXNE và các cờ lỗi đường truyền (ORE, FE, NE, PE), "
        "tránh tình trạng treo vòng lặp ngắt nếu xảy ra nhiễu hoặc tràn bộ đệm phần cứng."
    )

    doc.add_h2("5.2 Cấu trúc Vùng đệm vòng trên SRAM nội (0x2000xxxx)")
    doc.add_code_block(
        "typedef struct {\n"
        "    uint8_t buffer[256];              // Cấp phát tĩnh trong .bss trên SRAM (0x2000xxxx)\n"
        "    uint8_t * volatile pHead;         // Con trỏ GHI — chỉ cập nhật trong USART2_IRQHandler\n"
        "    uint8_t * volatile pTail;         // Con trỏ ĐỌC — chỉ cập nhật trong App_MCU2_Loop\n"
        "    uint8_t *pEnd;                    // Địa chỉ biên trên &buffer[256] để quay vòng\n"
        "    volatile uint32_t overflow_count; // Đếm số byte bị tràn khi đầy\n"
        "    volatile uint32_t total_rx_bytes; // Tổng byte đã nhận qua ngắt\n"
        "} CircularBuffer_t;"
    )
    doc.add_bullet([("Vùng đệm do SRAM cấp: ", {"bold": True}), ("Thanh ghi nhận phần cứng USART_DR trên STM32F103 chỉ giữ được 1 byte. Mảng buffer[256] được cấp phát trên SRAM nội (48 KB), nên khi mở Live Expressions trong STM32CubeIDE sẽ thấy pHead, pTail mang địa chỉ dạng 0x2000xxxx.", {})])
    doc.add_bullet([("Kiểm tra dữ liệu bằng pHead != pTail: ", {"bold": True}), ("Khi pHead == pTail, vùng đệm rỗng. Khi ngắt ghi 1 byte vào *pHead và tăng pHead, điều kiện pHead != pTail đúng, vòng lặp chính App_MCU2_Loop() lấy byte tại *pTail rồi tăng pTail. Dùng 1 ô trống quy ước đầy là next(pHead) == pTail (sức chứa hữu dụng 255 byte).", {})])
    doc.add_bullet([("An toàn đồng thời (Lock-free SPSC): ", {"bold": True}), ("Do 1 bên chỉ sửa pHead (ISR) và 1 bên chỉ sửa pTail (Main) kết hợp từ khóa volatile, CPU Cortex-M3 đọc/ghi con trỏ 32-bit nguyên tử mà không cần tắt ngắt toàn cục khi đọc dữ liệu.", {})])

    # Section 6
    doc.add_h1("6. Cấu trúc mã nguồn & Kết quả kiểm chứng đã thực hiện")
    doc.add_h2("6.1 Tổ chức thư mục đồ án")
    doc.add_table(
        headers=["Thư mục / File chính", "Vai trò trong hệ thống"],
        rows=[
            ["common/circular_buffer.{h,c}\ncommon/uart_frame_protocol.{h,c}", "Module C chuẩn dùng chung cho cả ESP32 và STM32 (bộ đệm vòng SRAM pHead/pTail, CRC-16, bộ đóng gói & FSM tách Frame ADI Fig.13)."],
            ["mcu1_esp32_idf/", "Project ESP-IDF v6.1 cho ESP32: NimBLE scanner (ble_adv_scanner.c), UART2 event + retry (uart_link_esp32.c), console test menu (main.c)."],
            ["mcu2_stm32f103rct6/Core/\nHUONG_DAN_CUBEIDE.md", "Mã nguồn thanh ghi cho STM32F103RCT6 (board_pins.h, uart_hw_stm32.c, smart_device_stm32.c, app_mcu2.c), bản sao common/ đồng bộ SHA-256 và hướng dẫn tích hợp CubeIDE."],
            ["android_ble_remote/", "Mã nguồn Java, AndroidManifest.xml, script build_apk.ps1 tạo APK cục bộ và bảng preset nRF Connect."],
            ["tools/", "frame_builder.py (tạo/giải mã gói BLE & UART) và test_protocol_and_cb.c (unit test & mô phỏng thanh ghi STM32)."],
            ["docs/", "Báo cáo kiến trúc, sơ đồ chân, mô tả giao thức và kịch bản trình diễn."],
        ],
        col_widths=[3100, 6255],
    )

    doc.add_h2("6.2 Tổng hợp kết quả biên dịch và kiểm thử thực tế")
    doc.add_table(
        headers=["Hạng mục kiểm tra", "Công cụ & Điều kiện", "Kết quả xác thực"],
        rows=[
            ["Unit test Circular Buffer & Frame Protocol + Mock STM32", "MinGW64 GCC (-std=c11 -Wall -Wextra -Werror -DUNIT_TEST_HOST)", "ĐẠT (0 cảnh báo, 0 lỗi): test_circular_buffer, test_uart_frame_protocol, test_stm32_end_to_end_mock -> ALL TESTS PASSED."],
            ["Python Frame Builder Self-Test", "Python 3.11.15 (frame_builder.py --self-test)", "ĐẠT: Khớp chuẩn CRC-16/CCITT-FALSE (\"123456789\" -> 0x29B1), vector Frame UART Fig.13 và BLE Mfg Data."],
            ["Đồng bộ mã nguồn dùng chung", "PowerShell Get-FileHash (SHA-256)", "ĐẠT: 4 file circular_buffer.{h,c} & uart_frame_protocol.{h,c} khớp SHA-256 tuyệt đối giữa common/ và mcu2_stm32f103rct6/Core/."],
            ["Biên dịch Firmware MCU1 (ESP32)", "ESP-IDF v6.1 (idf.py build tại đường dẫn không chứa '&')", "ĐẠT: Project build complete. Sinh mcu1_esp32_ble_uart_bridge.bin (0x6fa70 bytes, còn trống 56% phân vùng app)."],
            ["Build & Cài đặt App Android", "JDK 17 + Android SDK Build-Tools 35 + ADB trên Google Pixel 6", "Bản kiểm thử ban đầu đạt xác minh chữ ký v2/v3, cài đặt và khởi chạy trên Pixel 6."],
        ],
        col_widths=[2500, 2755, 4100],
    )
    doc.add_callout(
        "Lưu ý quan trọng khi build ESP-IDF trên Windows",
        "Ninja có thể gặp lỗi khi đường dẫn dự án chứa ký tự '&'. "
        "Clone vào thư mục có đường dẫn đơn giản, ví dụ C:\\dev\\smarthome-ble, trước khi chạy idf.py build hoặc idf.py flash.",
        fill="FEF3C7",
        accent="D97706",
    )

    # Section 7
    doc.add_h1("7. Lộ trình nạp mạch, Kịch bản Demo 10 điểm & Bộ câu hỏi vấn đáp")
    doc.add_h2("7.1 Kịch bản trình diễn bảo vệ đồ án")
    doc.add_bullet([("Kịch bản 1 — Điều khiển End-to-End từ Pixel 6: ", {"bold": True}), ("Trên ứng dụng SmartHome BLE (Pixel 6), bấm Relay 1 ON, kéo PWM lên 50%, kéo Servo 90° → quan sát gói BLE và UART Fig.13 trên điện thoại, log nhận BLE trên monitor ESP32, thiết bị thật trên STM32 hoạt động ngay lập tức và ESP32 nhận về Frame CMD_ACK kèm trạng thái.", {})])
    doc.add_bullet([("Kịch bản 2 — Chứng minh SRAM Circular Buffer (Live Expressions): ", {"bold": True}), ("Chạy Debug trên STM32CubeIDE, mở Live Expressions theo dõi g_uart2_rx_cb.buffer (địa chỉ 0x2000xxxx), g_uart2_rx_cb.pHead, g_uart2_rx_cb.pTail và biểu thức pHead != pTail khi gửi lệnh liên tục.", {})])
    doc.add_bullet([("Kịch bản 3 — Chứng minh Frame Protocol chống nhiễu & CRC/Retry: ", {"bold": True}), ("Trên terminal monitor của ESP32, nhấn phím 'e' → ESP32 chủ động chèn 3 byte nhiễu {0x13, 0x37, 0xFF} trước 0xAB 0xCD và đảo bit CRC_L ở lần gửi 1 → STM32 bỏ qua nhiễu, bắt được lỗi BAD_CRC, trả CMD_NACK → ESP32 tự gửi lại lần 2 và nhận CMD_ACK thành công.", {})])

    doc.add_h2("7.2 Câu hỏi vấn đáp thường gặp & Điểm ăn điểm")
    doc.add_table(
        headers=["Câu hỏi của Giảng viên", "Câu trả lời chuẩn xác theo hệ thống đã làm"],
        rows=[
            ["1. Vùng đệm vòng do VĐK cấp hay do SRAM cấp?", "Thanh ghi USART_DR phần cứng của STM32F103 chỉ chứa được 1 byte. Vùng đệm vòng g_uart2_rx_cb.buffer[256] cùng pHead, pTail là vùng nhớ do lập trình viên khai báo và cấp phát trên SRAM nội (địa chỉ 0x2000xxxx)."],
            ["2. Kiểm tra dữ liệu có trong buffer bằng cách nào? Tại sao dùng volatile?", "Kiểm tra điều kiện pHead != pTail (rỗng khi pHead == pTail). Phải khai báo pHead, pTail là volatile để trình biên dịch không tối ưu cache vào thanh ghi CPU vì pHead thay đổi bất đồng bộ trong ngắt USART2_IRQHandler."],
            ["3. Tại sao chọn cấu trúc Frame 0xAB 0xCD ... 0xE1 0xE2 CRC16?", "Tuân thủ đúng Figure 13 tài liệu uart-a-hardware-communication-protocol.pdf: Header lọc nhiễu đầu khung, DL giới hạn độ dài payload (<=32B), Trailer xác nhận kết thúc khung và CRC-16 phát hiện sai bit ngẫu nhiên để gửi NACK yêu cầu truyền lại."],
            ["4. Thanh ghi BRR của USART2 được tính như thế nào?", "USART2 (0x40004400) nằm trên bus APB1 (PCLK1 = 36 MHz). Với baud 115200: BRR = 36,000,000 / 115,200 ≈ 313 (0x0139), sai số chỉ ~0.16%."],
            ["5. Tại sao dùng BLE Advertising mà không Pair/Connect GATT?", "Đề bài yêu cầu điện thoại advertise để MCU1 nhận rồi truyền có dây. Cách Connectionless giúp phát lệnh tức thời bằng Manufacturer Data (0xFF), tiết kiệm năng lượng và không tốn thời gian thiết lập kết nối GATT; dùng SEQ để loại bỏ gói phát lặp."],
        ],
        col_widths=[3400, 5955],
    )


def generate_docx(out_path: str) -> tuple[int, int]:
    doc = DocxBuilder()
    populate_report(doc)

    files: dict[str, bytes] = {
        "[Content_Types].xml": build_content_types_xml().encode("utf-8"),
        "_rels/.rels": build_root_rels_xml().encode("utf-8"),
        "docProps/core.xml": build_core_props_xml().encode("utf-8"),
        "docProps/app.xml": build_app_props_xml().encode("utf-8"),
        "word/_rels/document.xml.rels": build_doc_rels_xml().encode("utf-8"),
        "word/styles.xml": build_styles_xml().encode("utf-8"),
        "word/numbering.xml": build_numbering_xml().encode("utf-8"),
        "word/settings.xml": build_settings_xml().encode("utf-8"),
        "word/header1.xml": build_header_xml().encode("utf-8"),
        "word/footer1.xml": build_footer_xml().encode("utf-8"),
        "word/document.xml": doc.build_document_xml().encode("utf-8"),
    }

    with zipfile.ZipFile(out_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for name, data in files.items():
            zf.writestr(name, data)

    return doc.para_count, doc.table_count


def validate_docx(path: str) -> None:
    with zipfile.ZipFile(path, "r") as zf:
        bad = zf.testzip()
        if bad is not None:
            raise RuntimeError(f"Corrupt zip entry: {bad}")
        for name in zf.namelist():
            if name.endswith(".xml") or name.endswith(".rels"):
                ET.fromstring(zf.read(name))


def main() -> int:
    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out_path = os.path.join(repo_root, "docs", "Bao_Cao_Kien_Truc_va_Phuong_An_Thuc_Hien.docx")
    paras, tables = generate_docx(out_path)
    validate_docx(out_path)
    size_bytes = os.path.getsize(out_path)
    print(f"GENERATED: {out_path}")
    print(f"SIZE: {size_bytes} bytes | PARAGRAPHS: {paras} | TABLES: {tables} | OOXML VALIDATION: OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
