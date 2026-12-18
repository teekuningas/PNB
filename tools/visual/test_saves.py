#!/usr/bin/env python3
"""Check game saves in real browser storage: playwright-python tools/visual/test_saves.py."""

import argparse
import xml.etree.ElementTree as ET
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path
from threading import Thread

from playwright.sync_api import sync_playwright

from test_touch import QuietHandler, canvas_point


def keys(page, *sequence):
    page.bring_to_front()
    for key in sequence:
        page.keyboard.press(key, delay=90)
        page.wait_for_timeout(150)


def open_game(context, url):
    page = context.new_page()
    page.goto(url)
    page.wait_for_function("window.__pnbReady && Module._pnb_idbfs_ready")
    return page


def open_save(page):
    keys(page, "ArrowDown", "Enter", "Enter", "Enter", "Enter", "ArrowLeft", "Enter")


def read(page, slot):
    return page.evaluate("""i => {
        const path = `/saves/season_${i}.xml`;
        return FS.analyzePath(path).exists ? FS.readFile(path, {encoding: 'utf8'}) : null;
    }""", slot)


def check_saves(context, url, screenshots):
    first = open_game(context, url)
    # Seed two unusable slots in the format used by previous browser releases.
    first.evaluate("""() => new Promise((resolve, reject) => {
        FS.writeFile('/saves/season_2.xml', '<season version="1" />');
        FS.writeFile('/saves/season_3.xml', '<broken');
        FS.syncfs(false, error => error ? reject(error) : resolve());
    })""")
    second = open_game(context, url.replace("lang=en", "lang=fi"))
    open_save(first)
    keys(first, "Enter")
    original = read(first, 0)
    assert original and '<season version="3"' in original and '<alternate_kit ' in original
    check = open_game(context, url)
    assert read(check, 0) == original
    check.close()

    open_save(second)
    if screenshots:
        second.screenshot(path=screenshots / "save-replace.png")
    keys(second, "ArrowDown", "Enter")
    other = read(second, 1)
    assert other
    second.close()
    first.close()
    page = open_game(context, url)
    assert read(page, 0) == original, "a stale tab erased the first tab's save"
    assert read(page, 1) == other
    assert read(page, 2) == '<season version="1" />' and read(page, 3) == "<broken"

    open_save(page)
    # Queue the save behind another writer, then abort it after the put succeeds.
    page.evaluate("""() => {
        const blocker = IDBFS.dbs['/saves'].transaction(IDBFS.DB_STORE_NAME, 'readwrite');
        const store = blocker.objectStore(IDBFS.DB_STORE_NAME);
        function hold() {
            if (!window.unblock) store.get('/saves/season_2.xml').onsuccess = hold;
        }
        hold();
        const put = IDBObjectStore.prototype.put;
        IDBObjectStore.prototype.put = function(value, key) {
            const request = put.call(this, value, key);
            if (key === '/saves/season_2.xml') {
                IDBObjectStore.prototype.put = put;
                request.addEventListener('success', () => {
                    request.transaction.abort();
                    window.aborted = true;
                });
            }
            return request;
        };
    }""")
    keys(page, "ArrowDown", "ArrowDown", "Enter")
    keys(page, "ArrowDown", "Escape")
    page.mouse.click(80, 32)  # The usual Back button.
    page.wait_for_timeout(150)
    assert read(page, 2) == '<season version="1" />'
    page.evaluate("window.unblock = true")
    page.wait_for_function("window.aborted")
    page.wait_for_timeout(150)
    assert read(page, 2) == '<season version="1" />', "failed replacement changed the local slot"
    if screenshots:
        page.screenshot(path=screenshots / "save-failed.png")
    check = open_game(context, url)
    assert read(check, 2) == '<season version="1" />', "failed replacement changed the stored slot"
    check.close()
    keys(page, "Enter")  # Retry the same slot without leaving the screen.
    replacement = read(page, 2)
    assert '<season version="3"' in replacement
    keys(page, "Enter", "ArrowDown", "ArrowDown", "ArrowDown", "Enter")
    page.reload()
    page.wait_for_function("window.__pnbReady && Module._pnb_idbfs_ready")
    assert [read(page, i) for i in range(4)] == [original, other, replacement, replacement]
    open_save(page)
    page.evaluate("Module._pnb_idbfs_ready = false")
    keys(page, "Enter")
    assert read(page, 0) == original, "unavailable storage must not replace a playable save"
    page.evaluate("Module._pnb_idbfs_ready = true")
    keys(page, "ArrowDown", "ArrowDown", "ArrowDown", "ArrowDown", "Enter")
    assert read(page, 4), "the Season remains open for a retry"
    print("Season: separate tabs, failed transaction, retry and replacement of both unusable slots passed")


def check_club_kits(context, url, screenshots):
    page = open_game(context, url)
    page.wait_for_function("__pnbPad.isActive()")

    def kits(path):
        xml = page.evaluate("path => FS.readFile(path, {encoding: 'utf8'})", path)
        club = ET.fromstring(xml).find("team[@id='t1']")
        return club.find("kit").attrib, club.find("alternate_kit").attrib

    def tap(x, y):
        page.touchscreen.tap(*canvas_point(page, x, y))
        page.wait_for_timeout(160)

    home, away = kits("/data/teams.xml")
    tap(960, 559)  # Clubs.
    tap(1600, 690)  # Away preview.
    tap(1185, 808)  # Forest Green jersey swatch.
    path = "/saves/teams/teams.xml"
    page.wait_for_function("path => FS.analyzePath(path).exists && Module.pnbWrites.get(path)?.status === 0", arg=path)
    if screenshots:
        page.screenshot(path=screenshots / "club-kit-away.png")
    page.reload()
    page.wait_for_function("window.__pnbReady && Module._pnb_idbfs_ready")
    assert kits(path) == (home, {**away, "jersey": "#15783c"}), "only the away jersey edit should survive reload"
    print("Clubs: touchscreen away-kit edit survived reload without changing the home kit")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--screenshots", type=Path)
    screenshots = parser.parse_args().screenshots
    if screenshots:
        screenshots.mkdir(parents=True, exist_ok=True)
    site = Path(__file__).resolve().parents[2] / "dist/web"
    assert (site / "play/build-id").is_file(), "build the browser game first"
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(QuietHandler, directory=site)) as server:
        Thread(target=server.serve_forever, daemon=True).start()
        try:
            with sync_playwright() as playwright:
                browser = playwright.chromium.launch(
                    args=["--enable-unsafe-swiftshader", "--use-gl=angle", "--use-angle=swiftshader"]
                )
                url = f"http://127.0.0.1:{server.server_port}/play/"
                context = browser.new_context(viewport={"width": 960, "height": 540}, service_workers="block")
                check_saves(context, url + "?lang=en", screenshots)
                context.close()
                context = browser.new_context(
                    viewport={"width": 667, "height": 375}, has_touch=True, is_mobile=True, service_workers="block"
                )
                check_club_kits(context, url + "?lang=fi", screenshots)
                browser.close()
        finally:
            server.shutdown()


if __name__ == "__main__":
    main()
