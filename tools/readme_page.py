"""Render a Markdown file as a stand-alone web page for GitHub Pages.

    python tools/readme_page.py <out_dir> [--src FILE] [--root DIR] [--branch NAME] [--note HTML]

Writes <out_dir>/index.html and copies docs/images next to it, so the page
shows the file with its pictures. Links to other files in the repository
point to them on GitHub, on --branch. Defaults: README.md of this checkout on
Version_3, published at https://andy-daws.github.io/FluidDial/readme/.
--root renders a file from another checkout (the S3 page renders
docs/S3-Wiring.md from a worktree of the s3-35b branch). Needs the "markdown"
package (pip install markdown); run by .github/workflows/installer.yml.
"""

import argparse
import html
import posixpath
import re
import shutil
import sys
from pathlib import Path

import markdown

REPO = "https://github.com/Andy-Daws/FluidDial"
HERE = Path(__file__).resolve().parent.parent
DEFAULT_NOTE = 'To flash a pendant, use the <a href="../">web installer</a>.'

TEMPLATE = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title}</title>
<style>
  :root {{
    --bg: #ffffff; --fg: #1f2328; --muted: #59636e; --border: #d1d9e0;
    --code-bg: #f6f8fa; --link: #0969da;
  }}
  @media (prefers-color-scheme: dark) {{
    :root {{
      --bg: #0d1117; --fg: #e6edf3; --muted: #9198a1; --border: #3d444d;
      --code-bg: #161b22; --link: #4493f8;
    }}
  }}
  body {{
    margin: 0; background: var(--bg); color: var(--fg);
    font: 16px/1.6 -apple-system, BlinkMacSystemFont, "Segoe UI", Helvetica, Arial, sans-serif;
  }}
  main {{ max-width: 860px; margin: 0 auto; padding: 24px 16px 64px; }}
  a {{ color: var(--link); text-decoration: none; }}
  a:hover {{ text-decoration: underline; }}
  h1, h2 {{ border-bottom: 1px solid var(--border); padding-bottom: .3em; }}
  h1 {{ font-size: 2em; }} h2 {{ font-size: 1.5em; margin-top: 1.6em; }}
  h3 {{ font-size: 1.25em; margin-top: 1.4em; }}
  img {{ max-width: 100%; height: auto; }}
  code {{ background: var(--code-bg); padding: .15em .35em; border-radius: 6px; font-size: 85%; }}
  pre {{ background: var(--code-bg); padding: 16px; border-radius: 6px; overflow-x: auto; }}
  pre code {{ background: none; padding: 0; font-size: 85%; }}
  table {{ border-collapse: collapse; display: block; overflow-x: auto; margin: 1em 0; }}
  th, td {{ border: 1px solid var(--border); padding: 6px 13px; text-align: left; }}
  th {{ background: var(--code-bg); }}
  blockquote {{ margin: 0; padding: 0 1em; color: var(--muted); border-left: .25em solid var(--border); }}
  hr {{ border: 0; border-top: 1px solid var(--border); margin: 24px 0; }}
  .source {{ color: var(--muted); font-size: 14px; }}
</style>
</head>
<body>
<main>
<p class="source">From the <a href="{repo}">FluidDial repository</a> on GitHub. {note}</p>
{body}
</main>
</body>
</html>
"""


def fix_links(text, src_dir, images, branch):
    """Point Markdown links to repository files (not pictures) to GitHub.

    src_dir: the Markdown file's folder, relative to the repository root.
    images: the docs/images folder as the Markdown file links to it.
    """
    def md_link(m):
        label, target = m.group(1), m.group(2)
        if re.match(r"(https?:|mailto:|#)", target) or target.startswith(images + "/"):
            return m.group(0)
        path = posixpath.normpath(posixpath.join(src_dir, target))
        return f"[{label}]({REPO}/blob/{branch}/{path})"

    return re.sub(r"(?<!!)\[([^\]]*)\]\(([^)\s]+)\)", md_link, text)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out", nargs="?", default="_site/readme")
    ap.add_argument("--src", default="README.md", help="Markdown file, relative to --root")
    ap.add_argument("--root", default=str(HERE), help="repository checkout to read from")
    ap.add_argument("--branch", default="Version_3", help="branch for links to GitHub")
    ap.add_argument("--note", default=DEFAULT_NOTE, help="HTML after the source line")
    a = ap.parse_args()
    root, out = Path(a.root).resolve(), Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    src = root / a.src
    src_dir = posixpath.dirname(a.src.replace("\\", "/"))
    images = posixpath.relpath("docs/images", src_dir or ".")
    text = src.read_text(encoding="utf-8")
    first = re.search(r"^#\s+(.+)$", text, re.M)
    title = first.group(1).strip() if first else "FluidDial"
    body = markdown.markdown(fix_links(text, src_dir, images, a.branch),
                             extensions=["tables", "fenced_code", "sane_lists", "toc"])
    # A diagram opens full size when clicked
    body = re.sub(r'(<img [^>]*src="([^"]+\.svg)"[^>]*>)', r'<a href="\2">\1</a>', body)
    (out / "index.html").write_text(
        TEMPLATE.format(title=html.escape(title), repo=REPO, note=a.note, body=body), encoding="utf-8"
    )
    shutil.copytree(root / "docs" / "images", out / images, dirs_exist_ok=True)
    print(f"wrote {out / 'index.html'}")


if __name__ == "__main__":
    main()
