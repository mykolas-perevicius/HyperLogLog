"""Optional offline smoke test with Python Playwright and Chromium."""
from pathlib import Path
from shutil import which

from playwright.sync_api import expect, sync_playwright

DOCS = Path(__file__).resolve().parents[1] / "docs"
BASE = "http://127.0.0.1:8150/"


def check(page):
    errors = []

    def serve(route):
        for name in ("index.html", "counters.js"):
            if route.request.url == BASE + name:
                route.fulfill(path=DOCS / name)
                return
        errors.append(route.request.url)
        route.abort()

    page.on("pageerror", lambda error: errors.append(str(error)))
    page.route("**/*", serve)
    page.goto(BASE + "index.html")
    page.click('a[href="#text"]')
    page.click("#example")
    truth = page.locator("#truth")
    expect(truth).to_have_text("8,240")
    expect(page.locator("#approx")).to_have_text("8,138")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    page.click("#clear")
    page.fill("#paste", "tea\ntea\n葉\n\n🌻")
    expect(truth).to_have_text("4")

    def upload(data):
        page.set_input_files("#file", {
            "name": "case.txt", "mimeType": "text/plain", "buffer": data
        })

    upload(b"A\na\n\na\n")
    expect(truth).to_have_text("3")
    page.eval_on_selector("#drop", r"""el => {
        const dt = new DataTransfer();
        dt.items.add(new File(['alpha\nbeta\nalpha'], 'test.txt'));
        el.dispatchEvent(new DragEvent('drop', {dataTransfer: dt}));
    }""")
    expect(truth).to_have_text("2")
    upload(b"\xff")
    expect(page.locator("#status")).to_contain_text("UTF-8")
    upload(b"x" * (4 * 1024 * 1024 + 1))
    expect(page.locator("#status")).to_contain_text("exceeds")

    page.click('a[href="#merge"]')
    expect(page.locator("#merged")).to_have_text("16,211")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    for key, expected in [("Home", "20,000"), ("End", "10,000")]:
        page.locator("#overlap").press(key)
        expect(page.locator("#visitors")).to_have_text(expected)
    page.click('a[href="#compare"]')
    page.click("#play")
    expect(page.locator("#play")).to_contain_text("Pause")
    page.click("#play")
    expect(page.locator("#play")).to_contain_text("Resume")
    assert not errors, errors


if __name__ == "__main__":
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=which("chromium"))
        for width, height in [(1440, 1050), (402, 874)]:
            page = browser.new_page(viewport={"width": width, "height": height},
                                    offline=True)
            check(page)
            page.close()
            print(f"Passed offline at {width} x {height}")
        browser.close()
