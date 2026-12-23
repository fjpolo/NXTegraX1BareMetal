#!/usr/bin/env python3
"""Build Tegra_X1_Bare_Metal_Course.epub from course/*.md using only stdlib."""
import html
import os
import re
import uuid
import zipfile

COURSE_DIR = os.path.dirname(os.path.abspath(__file__))
OUT_EPUB = os.path.join(COURSE_DIR, "Tegra_X1_Bare_Metal_Course.epub")

CHAPTERS = [
    ("00-syllabus.md", "Syllabus & Architecture"),
    ("01-bpmp-and-hekate-chainload.md", "Module 1: BPMP & Hekate Chainloading"),
    ("02-display-engine-and-framebuffer.md", "Module 2: Tegra Display Engine & Framebuffers"),
    ("03-ccplex-aarch64-and-mmu.md", "Module 3: Cortex-A57, MMU & Caches"),
    ("04-smp-multicore-and-gpio.md", "Module 4: 4-Core SMP, GPIO & RCM Reboot"),
    ("05-maxwell-gm20b-and-next-steps.md", "Module 5: Maxwell GM20B GPU & Next Steps"),
    ("06-datasheets-and-register-reference.md", "Module 6: Datasheets, Theory & Register Reference"),
]


def inline_md(text: str) -> str:
    esc = html.escape(text)
    esc = re.sub(r"`([^`]+)`", r"<code>\1</code>", esc)
    esc = re.sub(r"\*\*([^*]+)\*\*", r"<strong>\1</strong>", esc)
    esc = re.sub(r"\*([^*]+)\*", r"<em>\1</em>", esc)
    esc = re.sub(r"\[([^\]]+)\]\(([^)]+)\)", r'<a href="\2">\1</a>', esc)
    return esc


def md_to_xhtml(md_text: str, title: str) -> str:
    lines = md_text.splitlines()
    out = []
    in_code = False
    in_ul = False
    in_ol = False
    in_table = False
    table_header_done = False

    def close_lists():
        nonlocal in_ul, in_ol
        if in_ul:
            out.append("</ul>")
            in_ul = False
        if in_ol:
            out.append("</ol>")
            in_ol = False

    def close_table():
        nonlocal in_table, table_header_done
        if in_table:
            out.append("</tbody></table>")
            in_table = False
            table_header_done = False

    for line in lines:
        if line.startswith("```"):
            close_lists()
            close_table()
            if not in_code:
                out.append("<pre><code>")
                in_code = True
            else:
                out.append("</code></pre>")
                in_code = False
            continue
        if in_code:
            out.append(html.escape(line))
            continue

        s = line.strip()
        if not s:
            close_lists()
            close_table()
            continue

        if s == "---":
            close_lists()
            close_table()
            out.append("<hr/>")
            continue

        if s.startswith("|") and s.endswith("|"):
            close_lists()
            cells = [c.strip() for c in s[1:-1].split("|")]
            if all(re.match(r"^:?-{2,}:?$", c) for c in cells):
                continue
            if not in_table:
                out.append("<table><thead><tr>")
                for c in cells:
                    out.append(f"<th>{inline_md(c)}</th>")
                out.append("</tr></thead><tbody>")
                in_table = True
                table_header_done = True
            else:
                out.append("<tr>")
                for c in cells:
                    out.append(f"<td>{inline_md(c)}</td>")
                out.append("</tr>")
            continue
        else:
            close_table()

        m_h = re.match(r"^(#{1,4})\s+(.*)$", s)
        if m_h:
            close_lists()
            lvl = len(m_h.group(1))
            out.append(f"<h{lvl}>{inline_md(m_h.group(2))}</h{lvl}>")
            continue

        m_ul = re.match(r"^[-*]\s+(.*)$", s)
        if m_ul:
            if in_ol:
                out.append("</ol>")
                in_ol = False
            if not in_ul:
                out.append("<ul>")
                in_ul = True
            out.append(f"<li>{inline_md(m_ul.group(1))}</li>")
            continue

        m_ol = re.match(r"^\d+\.\s+(.*)$", s)
        if m_ol:
            if in_ul:
                out.append("</ul>")
                in_ul = False
            if not in_ol:
                out.append("<ol>")
                in_ol = True
            out.append(f"<li>{inline_md(m_ol.group(1))}</li>")
            continue

        close_lists()
        out.append(f"<p>{inline_md(s)}</p>")

    close_lists()
    close_table()
    if in_code:
        out.append("</code></pre>")

    body = "\n".join(out)
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<!DOCTYPE html>\n'
        '<html xmlns="http://www.w3.org/1999/xhtml" xml:lang="en">\n'
        f"<head><title>{html.escape(title)}</title>"
        '<link rel="stylesheet" type="text/css" href="style.css"/></head>\n'
        f"<body>\n{body}\n</body>\n</html>\n"
    )


def build():
    book_id = str(uuid.uuid4())
    css = (
        "body { font-family: -apple-system, Georgia, serif; line-height: 1.5; margin: 1.2em; color: #1a1a1a; }\n"
        "h1, h2, h3 { font-family: -apple-system, sans-serif; color: #0b3d5c; margin-top: 1.2em; }\n"
        "code { font-family: monospace; background: #f2f4f7; padding: 0.1em 0.3em; border-radius: 3px; font-size: 0.9em; }\n"
        "pre { background: #f2f4f7; padding: 0.8em; overflow-x: auto; border-radius: 5px; font-size: 0.82em; }\n"
        "pre code { background: none; padding: 0; }\n"
        "table { border-collapse: collapse; width: 100%; margin: 1em 0; font-size: 0.85em; }\n"
        "th, td { border: 1px solid #ccc; padding: 0.4em 0.6em; text-align: left; }\n"
        "th { background: #eef3f7; }\n"
    )

    manifest_items = [
        '<item id="css" href="style.css" media-type="text/css"/>',
        '<item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>',
        '<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>',
    ]
    spine_items = []
    nav_links = []
    ncx_points = []
    xhtml_files = {}

    for idx, (fname, title) in enumerate(CHAPTERS):
        path = os.path.join(COURSE_DIR, fname)
        with open(path, "r", encoding="utf-8") as f:
            md_text = f.read()
        xname = f"chap_{idx:02d}.xhtml"
        xhtml_files[xname] = md_to_xhtml(md_text, title)
        cid = f"c{idx:02d}"
        manifest_items.append(f'<item id="{cid}" href="{xname}" media-type="application/xhtml+xml"/>')
        spine_items.append(f'<itemref idref="{cid}"/>')
        nav_links.append(f'<li><a href="{xname}">{html.escape(title)}</a></li>')
        ncx_points.append(
            f'<navPoint id="np{idx}" playOrder="{idx+1}">'
            f"<navLabel><text>{html.escape(title)}</text></navLabel>"
            f'<content src="{xname}"/></navPoint>'
        )

    nav_xhtml = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<!DOCTYPE html>\n'
        '<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops">\n'
        "<head><title>Table of Contents</title><link rel=\"stylesheet\" type=\"text/css\" href=\"style.css\"/></head>\n"
        "<body><nav epub:type=\"toc\" id=\"toc\"><h1>Tegra X1 Bare-Metal Course</h1><ol>\n"
        + "\n".join(nav_links)
        + "\n</ol></nav></body></html>\n"
    )

    toc_ncx = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">\n'
        f'<head><meta name="dtb:uid" content="{book_id}"/></head>\n'
        "<docTitle><text>Tegra X1 Bare-Metal Engineering Course</text></docTitle>\n"
        "<navMap>\n" + "\n".join(ncx_points) + "\n</navMap>\n</ncx>\n"
    )

    content_opf = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<package xmlns="http://www.idpf.org/opf/2007/opf" version="3.0" unique-identifier="uid">\n'
        '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/">\n'
        f'<dc:identifier id="uid">urn:uuid:{book_id}</dc:identifier>\n'
        "<dc:title>Tegra X1 Bare-Metal Engineering Course</dc:title>\n"
        "<dc:creator>SwitchDemakes</dc:creator>\n"
        "<dc:language>en</dc:language>\n"
        '<meta property="dcterms:modified">2026-12-22T17:56:00Z</meta>\n'
        "</metadata>\n<manifest>\n"
        + "\n".join(manifest_items)
        + '\n</manifest>\n<spine toc="ncx">\n'
        + "\n".join(spine_items)
        + "\n</spine>\n</package>\n"
    )

    container_xml = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">\n'
        "<rootfiles>\n"
        '<rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/>\n'
        "</rootfiles>\n</container>\n"
    )

    with zipfile.ZipFile(OUT_EPUB, "w") as zf:
        zf.writestr("mimetype", "application/epub+zip", compress_type=zipfile.ZIP_STORED)
        zf.writestr("META-INF/container.xml", container_xml, compress_type=zipfile.ZIP_DEFLATED)
        zf.writestr("OEBPS/content.opf", content_opf, compress_type=zipfile.ZIP_DEFLATED)
        zf.writestr("OEBPS/nav.xhtml", nav_xhtml, compress_type=zipfile.ZIP_DEFLATED)
        zf.writestr("OEBPS/toc.ncx", toc_ncx, compress_type=zipfile.ZIP_DEFLATED)
        zf.writestr("OEBPS/style.css", css, compress_type=zipfile.ZIP_DEFLATED)
        for xname, xcontent in xhtml_files.items():
            zf.writestr(f"OEBPS/{xname}", xcontent, compress_type=zipfile.ZIP_DEFLATED)


if __name__ == "__main__":
    build()
    print(f"Created {OUT_EPUB}")

