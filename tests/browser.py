"""Run offline page checks on one engine or all three."""
from pathlib import Path
import os
import sys

from playwright.sync_api import expect, sync_playwright

DOCS = Path(__file__).resolve().parents[1] / "docs"
BASE = "http://127.0.0.1:8150/"


def check(page, touch):
    activate = page.tap if touch else page.click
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
    # WebKit offline emulation blocks local File reads. Only the two
    # allowlisted files are fulfilled from disk. All other requests fail.
    if touch:
        page.evaluate("addEventListener('touchstart', () => window.touched = true)")
    activate("nav button")
    if touch:
        assert page.evaluate("window.touched")
    expect(page.locator("dialog")).to_be_visible()
    activate("dialog button")
    expect(page.locator("dialog")).to_be_hidden()
    activate('a[href="#text"]')
    activate("#example")
    truth = page.locator("#truth")
    expect(truth).to_have_text("8,240")
    expect(page.locator("#approx")).to_have_text("8,138")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    activate("#clear")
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
    page.fill("#paste", "keep\nthese\nlines\nplease")
    expect(truth).to_have_text("4")

    def snapshot():
        return (page.input_value("#paste"), page.inner_text('[data-view="text"] .stats'),
                page.inner_text("#repeats"), page.inner_text("#error"))

    original = snapshot()
    upload(b"\xff")
    expect(page.locator("#fileMessage")).to_contain_text("UTF-8")
    assert snapshot() == original, "Invalid UTF-8 replaced the input or result"
    upload(b"x" * (4 * 1024 * 1024 + 1))
    expect(page.locator("#fileMessage")).to_contain_text("exceeds")

    assert snapshot() == original, "Oversized file replaced the input or result"
    upload(b"one\r\none\ntwo\r\ntwo\n")
    expect(page.locator("#status")).to_have_text("4 lines")
    expect(truth).to_have_text("2")
    expect(page.locator("#approx")).to_have_text("2")
    expect(page.locator("#repeats")).to_have_text("2")

    activate('a[href="#merge"]')
    expect(page.locator("#merged")).to_have_text("16,211")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    for key, expected in [("Home", "20,000"), ("End", "10,000")]:
        page.locator("#overlap").press(key)
        expect(page.locator("#visitors")).to_have_text(expected)
    activate('a[href="#compare"]')
    activate("#play")
    expect(page.locator("#play")).to_contain_text("Pause")
    activate("#play")
    expect(page.locator("#play")).to_contain_text("Resume")
    activate("#play")
    expect(page.locator("#play")).to_contain_text("Pause")
    activate("#shuffle")
    expect(page.locator("#play")).to_contain_text("Replay")
    for slider in page.locator(".controls input").all():
        slider.press("End")
    expect(page.locator(".grid dd:first-of-type").first).to_have_text("1,000,000")
    expect(page.locator(".grid article:last-child dd").first).to_have_text("100,000")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    assert not errors, errors


if __name__ == "__main__":
    with sync_playwright() as pw:
        for name in sys.argv[1:] or ["chromium", "firefox", "webkit"]:
            path = os.getenv("CHROMIUM_PATH") if name == "chromium" else None
            browser = getattr(pw, name).launch(executable_path=path)
            for width, height, touch in [(402, 874, True), (1440, 1050, False)]:
                page = browser.new_page(viewport={"width": width, "height": height},
                                        has_touch=touch)
                check(page, touch)
                page.close()
                print(f"{name} {browser.version} passed {width}x{height} touch={touch}")
            browser.close()
