"""Run offline page checks on one engine or all three."""
from pathlib import Path
import os
import sys
import subprocess
from tempfile import TemporaryDirectory

from playwright.sync_api import expect, sync_playwright

DOCS = Path(__file__).resolve().parents[1] / "docs"
BASE = "http://127.0.0.1:8150/"


def check_tables(page, activate, large):
    activate('a[href="#table"]')
    panel = page.locator("#singleTable")

    def choose(source, data, name):
        source.locator(".upload").set_input_files({
            "name": name, "mimeType": "text/plain", "buffer": data
        })
        expect(source.locator(".pick span")).to_contain_text(name)

    def run(target):
        activate(target + " .run")
        expect(page.locator(target + " .progress")).to_have_text("Complete", timeout=30000)
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")

    csv = '\ufeffid,"last, first"\r\n1,"a,b"\r\n2,"a,b"\n3,"x""y"\n4,\n5\n6,"🌻\r\nabc"'.encode()
    choose(panel, csv, "quoted.csv")
    panel.locator(".column").select_option("2")
    run("#singleTable")
    expect(panel.locator(".value1")).to_have_text("3")
    expect(panel.locator(".value2")).to_have_text("3")
    expect(panel.locator(".details")).to_contain_text("6 / 2")
    # Compare the actual browser engine's parser with the CLI on identical bytes.
    with TemporaryDirectory() as tmp:
        binary = Path(tmp) / "hll"
        image = Path(tmp) / "out.hll"
        subprocess.run(["cc", "-std=c11", "cli.c", "hll.c", "-lm", "-o", binary],
                       cwd=DOCS.parent, check=True)
        subprocess.run([binary, "count", "--column", "2", "-o", image], input=csv, check=True)
        registers = page.evaluate("""async bytes => {
          const c = new ColumnCount(2);
          await scanTable(new Blob([new Uint8Array(bytes)]),44,true,[c]);
          return Array.from(c.sketch.regs);
        }""", list(csv))
        assert bytes(registers) == image.read_bytes()[13:-4]

    choose(panel, b"x,y,z\t1\nx,y,z\t2", "misleading.tsv")
    panel.locator(".sep").select_option("9")
    panel.locator(".header").select_option("no")
    panel.locator(".column").select_option("2")
    run("#singleTable")
    expect(panel.locator(".value1")).to_have_text("2")
    choose(panel, b'x\t"bad', "broken.tsv")
    activate("#singleTable .run")
    expect(panel.locator(".progress")).to_contain_text("Unclosed")
    expect(panel.locator(".value2")).to_have_text("—")
    activate("#singleTable .sampleData")
    expect(panel.locator(".pick")).to_contain_text("visits.csv")
    run("#singleTable")
    expect(panel.locator(".value1")).to_have_text("8,240")

    if large:
        # A real disk file. The browser should only request bounded slices.
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "large.csv"
            with path.open("wb") as f:
                tail = b"," + b"x" * 1014 + b"\n"
                for block in range(1024):
                    f.write(b"".join(f"{block*1024+i:08}".encode() + tail for i in range(1024)))
            assert path.stat().st_size == 2**30
            page.evaluate("""() => {
              window.readStats={reads:0,max:0};
              const read=Blob.prototype.arrayBuffer;
              Blob.prototype.arrayBuffer=function(){
                readStats.reads++;
                readStats.max=Math.max(readStats.max,this.size);
                if(this.size>65536) throw new Error("Unbounded read");
                return read.call(this);
              };
            }""")
            panel.locator(".upload").set_input_files(path)
            expect(panel.locator(".pick")).to_contain_text("large.csv")
            panel.locator(".header").select_option("no")
            activate("#singleTable .run")
            expect(panel.locator(".progress")).to_have_text("Complete", timeout=300000)
            expect(panel.locator(".notice")).to_contain_text("Exact counting stopped")
            expect(panel.locator(".details")).to_contain_text("1,048,576 / 0")
            expect(panel.locator(".value2")).to_have_text("1,083,536")
            stats = page.evaluate("readStats")
            assert stats == {"reads": 16385, "max": 65536}, stats
            print("Chromium 1 GiB file passed", stats)

    activate('a[href="#merge"]')
    activate("#rare")
    expect(page.locator("#simTruth")).to_have_text("100")
    expect(page.locator("#exampleRange")).to_contain_text("Zero is plausible")
    page.select_option("#sourceMode", "columns")
    pair = page.locator("#pairTable")
    sources = pair.locator(".source")
    choose(sources.first, b"A,B\na,b\nb,c\nc,c", "both.csv")
    run("#pairTable")
    expect(pair.locator(".details")).to_contain_text("3 / 2")
    expect(pair.locator(".value1")).to_have_text("3")
    expect(pair.locator(".value2")).to_have_text("2")
    page.select_option("#sourceMode", "files")
    choose(sources.last, b"id\tzone\nb\tx\nd\ty", "another.tsv")
    run("#pairTable")
    expect(pair.locator(".details")).to_contain_text("4 / 1")
    expect(pair.locator(".range")).to_contain_text("95%")
    page.select_option("#sourceMode", "example")


def check(page, touch, large):
    activate = page.tap if touch else page.click
    errors = []

    def serve(route):
        for name in ("index.html", "counters.js", "tables.js"):
            if route.request.url == BASE + name:
                route.fulfill(path=DOCS / name)
                return
        errors.append(route.request.url)
        route.abort()

    page.on("pageerror", lambda error: errors.append(str(error)))
    page.route("**/*", serve)
    page.goto(BASE + "index.html")
    # WebKit offline emulation blocks local File reads. Only the three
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
    check_tables(page, activate, large)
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
                check(page, touch, touch and name == "chromium")
                page.close()
                print(f"{name} {browser.version} passed {width}x{height} touch={touch}")
            browser.close()
