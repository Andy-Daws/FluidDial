"""Render README.md as a stand-alone web page for GitHub Pages.

    python tools/readme_page.py <out_dir>

Writes <out_dir>/index.html and copies docs/images next to it, so the page
at https://andy-daws.github.io/FluidDial/readme/ shows the README with its
pictures. Links to other files in the repository (docs/ESP-NOW.md, CLAUDE.md,
...) point to them on GitHub. Needs the "markdown" package (pip install
markdown); run by .github/workflows/installer.yml.
"""

import html
import re
import shutil
import sys
from pathlib import Path

import markdown

REPO = "https://github.com/Andy-Daws/FluidDial"
BRANCH = "Version_3"
ROOT = Path(__file__).resolve().parent.parent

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
<p class="source">From the <a href="{repo}">FluidDial repository</a> on GitHub. To flash a pendant, use the <a href="../">web installer</a>.</p>
{body}
</main>
</body>
</html>
"""


def repo_link(path):
    """A link to a file in the repository, on GitHub."""
    return f"{REPO}/blob/{BRANCH}/{path}"


def fix_links(text):
    # Markdown links to repository files, not pictures: point them to GitHub
    def md_link(m):
        label, target = m.group(1), m.group(2)
        if re.match(r"(https?:|mailto:|#)", target) or target.startswith("docs/images/"):
            return m.group(0)
        return f"[{label}]({repo_link(target)})"

    return re.sub(r"(?<!!)\[([^\]]*)\]\(([^)\s]+)\)", md_link, text)


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "_site/readme")
    out.mkdir(parents=True, exist_ok=True)
    text = (ROOT / "README.md").read_text(encoding="utf-8")
    first = re.search(r"^#\s+(.+)$", text, re.M)
    title = first.group(1).strip() if first else "FluidDial"
    body = markdown.markdown(fix_links(text), extensions=["tables", "fenced_code", "sane_lists"])
    (out / "index.html").write_text(
        TEMPLATE.format(title=html.escape(title), repo=REPO, body=body), encoding="utf-8"
    )
    shutil.copytree(ROOT / "docs" / "images", out / "docs" / "images", dirs_exist_ok=True)
    print(f"wrote {out / 'index.html'}")


if __name__ == "__main__":
    main()
