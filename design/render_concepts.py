"""Screenshot elements of an HTML page with headless Chrome.
Usage: shoot.py <html> <outdir> <scale> id[:name] ..."""
import sys, pathlib
from playwright.sync_api import sync_playwright

html, outdir, scale = sys.argv[1], pathlib.Path(sys.argv[2]), float(sys.argv[3])
outdir.mkdir(parents=True, exist_ok=True)
with sync_playwright() as p:
    b = p.chromium.launch(executable_path="/usr/bin/google-chrome", args=["--no-sandbox"])
    page = b.new_page(viewport={"width": 1700, "height": 1100}, device_scale_factor=scale)
    page.goto(pathlib.Path(html).resolve().as_uri())
    page.wait_for_timeout(600)
    page.evaluate("document.fonts.ready")
    for spec in sys.argv[4:]:
        el_id, _, name = spec.partition(":")
        out = outdir / f"{name or el_id}.png"
        page.locator(f"#{el_id}").screenshot(path=str(out))
        print(out)
    b.close()
