#!/usr/bin/env python3
"""Check game saves in real browser storage: playwright-python tools/visual/test_saves.py.

Covers two tabs saving different slots, a delayed then aborted browser write, unavailable storage, retry
and deliberate replacement of incompatible and unreadable saves. Exercises Clubs with mouse alone,
keyboard, simulated gamepad and touch: name editing, roster order, kit isolation, an imported club,
retry, reset, new identity after copying again, and preservation of the earlier Season.
"""

import argparse
import xml.etree.ElementTree as ET
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path
from threading import Thread

from playwright.sync_api import sync_playwright

from test_touch import QuietHandler, canvas_point, install_gamepad, press_gamepad, touch


EDITED_CATALOG = "/saves/teams/.editor.xml"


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


def reload_game(page):
    page.reload()
    page.wait_for_function("window.__pnbReady && Module._pnb_idbfs_ready")


def saved_catalog(page):
    page.wait_for_function(
        "path => Module.pnbWrites.get(path)?.status === 0", arg=EDITED_CATALOG
    )
    return ET.fromstring(page.evaluate("path => FS.readFile(path, {encoding: 'utf8'})", EDITED_CATALOG))


def open_save(page):
    keys(page, "ArrowDown", "Enter", "Enter", "Enter", "Enter", "ArrowLeft", "Enter")


def read(page, slot):
    return page.evaluate("""i => {
        const path = `/saves/season_${i}.xml`;
        return FS.analyzePath(path).exists ? FS.readFile(path, {encoding: 'utf8'}) : null;
    }""", slot)


def saved_season(page, slot):
    page.wait_for_function(
        "slot => Module.pnbWrites.get(`/saves/season_${slot}.xml`)?.status === 0", arg=slot
    )
    return read(page, slot)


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
    original = saved_season(first, 0)
    assert original and '<season version="4"' in original and '<alternate_kit ' in original
    season = ET.fromstring(original)
    assert season.get("num_clubs") == "12" and season.get("regular_format") == "3"
    assert len(season.findall("regular_matches/m")) == 30
    check = open_game(context, url)
    assert read(check, 0) == original
    check.close()

    open_save(second)
    if screenshots:
        second.screenshot(path=screenshots / "save-replace.png")
    keys(second, "ArrowDown", "Enter")
    other = saved_season(second, 1)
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
    replacement = saved_season(page, 2)
    assert '<season version="4"' in replacement
    keys(page, "Enter", "ArrowDown", "ArrowDown", "ArrowDown", "Enter")
    saved_season(page, 3)
    page.reload()
    page.wait_for_function("window.__pnbReady && Module._pnb_idbfs_ready")
    assert [read(page, i) for i in range(4)] == [original, other, replacement, replacement]
    open_save(page)
    page.evaluate("Module._pnb_idbfs_ready = false")
    keys(page, "Enter")
    assert read(page, 0) == original, "unavailable storage must not replace a playable save"
    page.evaluate("Module._pnb_idbfs_ready = true")
    keys(page, "ArrowDown", "ArrowDown", "ArrowDown", "ArrowDown", "Enter")
    assert saved_season(page, 4), "the Season remains open for a retry"
    print("Season: separate tabs, failed transaction, retry and replacement of both unusable slots passed")


def check_club_kits(context, url, screenshots):
    page = open_game(context, url)
    page.wait_for_function("__pnbPad.isActive()")

    def first_club(path):
        xml = page.evaluate("path => FS.readFile(path, {encoding: 'utf8'})", path)
        return ET.fromstring(xml).find("team[@id='t1']")

    def kits(path):
        club = first_club(path)
        return club.find("kit").attrib, club.find("alternate_kit").attrib

    def tap(x, y):
        page.touchscreen.tap(*canvas_point(page, x, y))
        page.wait_for_timeout(160)

    home, away = kits("/data/teams.xml")
    keys(page, "ArrowDown", "ArrowDown", "ArrowDown", "Enter")  # Clubs with the physical keyboard.
    assert not page.evaluate("__pnbPad.isActive()")
    cdp = context.new_cdp_session(page)
    x, y = canvas_point(page, 1600, 690)
    touch(cdp, "touchStart", {"x": x, "y": y, "id": 1})
    page.wait_for_timeout(160)
    assert not page.evaluate("__pnbPad.isActive()"), "waking the toolbar must not move the pressed canvas"
    touch(cdp, "touchEnd")
    page.wait_for_function("__pnbPad.isActive()")
    page.wait_for_timeout(160)
    tap(1185, 808)  # Forest Green jersey swatch.
    saved_catalog(page)
    if screenshots:
        page.screenshot(path=screenshots / "club-kit-away.png")
    tap(950, 290)  # Club name.
    tap(1065, 980)  # Period.
    tap(430, 706)  # q
    if screenshots:
        page.screenshot(path=screenshots / "club-touch-keyboard.png")
    tap(1430, 980)  # Done.
    saved_catalog(page)
    reload_game(page)
    assert kits(EDITED_CATALOG) == (home, {**away, "jersey": "#15783c"}), "only the away jersey edit should survive reload"
    assert first_club(EDITED_CATALOG).findtext("team_name") == "Vankkurit.q"
    print("Clubs: touchscreen name and away-kit edits survived reload without changing the home kit")


def check_desktop_clubs(context, url, screenshots):
    page = open_game(context, url)
    page.evaluate("""() => new Promise((resolve, reject) => {
        const stock = FS.readFile('/data/teams.xml', {encoding: 'utf8'});
        const imported = stock.match(/<team id="t1">[\\s\\S]*?<\\/team>/)[0].replace('Vankkurit', 'Imported');
        FS.mkdirTree('/saves/teams');
        FS.writeFile('/saves/teams/import.xml', imported);
        FS.syncfs(false, error => error ? reject(error) : resolve());
    })""")
    reload_game(page)
    open_save(page)
    keys(page, "Enter")
    season = saved_season(page, 0)
    assert season and "<team_name>Imported</team_name>" in season
    reload_game(page)

    def click(x, y):
        page.mouse.click(*canvas_point(page, x, y), delay=80)
        page.wait_for_timeout(160)

    def club():
        return saved_catalog(page).find("team[@id='t1']")

    click(960, 559)  # Clubs.
    click(950, 290)  # Club name.
    if screenshots:
        page.screenshot(path=screenshots / "club-mouse-keyboard.png")
    click(430, 706)  # q
    click(1430, 980)  # Done.
    assert club().findtext("team_name") == "Importedq"

    click(1515, 159)  # Roster.
    click(855, 295)  # First player's name.
    click(430, 706)  # q
    click(1215, 980)  # Cancel.
    click(1145, 295)  # First player's speed: 1.
    first = club().find("players/player")
    assert (first.get("id"), first.findtext("name"), first.findtext("speed")) == ("p101", "Saukko", "1")
    click(1790, 295)  # Move to slot 2.
    players = club().findall("players/player")
    assert (players[1].get("id"), players[1].findtext("name"), players[1].findtext("speed")) == ("p101", "Saukko", "1")

    reload_game(page)
    keys(page, "s", "s", "s", "Space", "Space")  # Keyboard 2 still navigates the outer menus.
    x, y = canvas_point(page, 880, 30)
    right, bottom = canvas_point(page, 1040, 100)
    header = {"x": x, "y": y, "width": right - x, "height": bottom - y}
    closed = page.screenshot(clip=header)
    keys(page, "Space")
    assert page.screenshot(clip=header) != closed, "keyboard activation opens the floating dialog"
    if screenshots:
        page.screenshot(path=screenshots / "club-physical-keyboard.png")
    keys(page, "ArrowUp", "Enter", "q", "w", "a", "s", "d", "Backspace", "Backspace", "Backspace", "Backspace", ".")
    # A browser key repeat during the same hold must not re-open the dialog on keyup.
    page.keyboard.down("Enter")
    page.wait_for_timeout(180)
    page.keyboard.down("Enter")
    page.wait_for_timeout(120)
    page.keyboard.up("Enter")
    assert club().findtext("team_name") == "Importedq.", "arrows choose keys and direct typing saves the same name"
    page.wait_for_timeout(160)
    assert page.screenshot(clip=header) == closed, "releasing the saving Enter must not reopen the dialog"

    reload_game(page)
    install_gamepad(page)
    for button in (13, 13, 13, 0, 0, 0, 12, 0, 13, 0):
        press_gamepad(page, 0, button)
    assert club().findtext("team_name") == "Importedq", "gamepad can erase and finish with the on-screen keyboard"
    assert club().findall("players/player")[1].findtext("speed") == "1"

    # Failed replacement must not touch the previous catalog, and the same edits can be retried.
    committed = page.evaluate("path => FS.readFile(path, {encoding: 'utf8'})", EDITED_CATALOG)
    page.evaluate("Module._pnb_idbfs_ready = false")
    click(1600, 690)  # Away preview.
    click(1185, 808)  # Green jersey.
    page.wait_for_function("path => Module.pnbWrites.get(path)?.status === 2", arg=EDITED_CATALOG)
    assert page.evaluate("path => FS.readFile(path, {encoding: 'utf8'})", EDITED_CATALOG) == committed
    page.evaluate("Module._pnb_idbfs_ready = true")
    click(1370, 65)  # Try Again.
    assert club().find("alternate_kit").get("jersey") == "#15783c"
    assert read(page, 0) == season, "editing clubs must not alter an existing Season file"

    click(1650, 65)
    click(1650, 65)  # Confirm reset.
    page.wait_for_function(
        "path => Module.pnbWrites.get(path)?.status === 0 && !FS.analyzePath(path).exists", arg=EDITED_CATALOG
    )
    reload_game(page)
    assert not page.evaluate("path => FS.analyzePath(path).exists", EDITED_CATALOG)
    assert page.evaluate("FS.analyzePath('/saves/teams/import.xml').exists")
    assert read(page, 0) == season

    click(960, 559)  # Clubs.
    click(1380, 295)  # Copy the imported club.
    old_copy = saved_catalog(page).findall("team")[-1]
    assert old_copy.findtext("team_name") == "Imported II"
    reload_game(page)
    click(960, 559)
    click(300, 922)  # The copy at the end of the catalog.
    click(1660, 295)
    click(1660, 295)  # Confirm deletion.
    assert saved_catalog(page).find(f"team[@id='{old_copy.get('id')}']") is None
    click(300, 178)  # The original imported club.
    click(1380, 295)
    new_copy = saved_catalog(page).findall("team")[-1]
    assert new_copy.findtext("team_name") == "Imported II" and new_copy.get("id") != old_copy.get("id")
    assert read(page, 0) == season
    print("Clubs: mouse, keyboard and simulated gamepad editing; save retry, reset and copy identity passed")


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
                context = browser.new_context(viewport={"width": 960, "height": 540}, service_workers="block")
                check_desktop_clubs(context, url + "?lang=en", screenshots)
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
