#!/usr/bin/env python3
"""Check profile storage, settings and saves in real browser storage:
    playwright-python tools/visual/test_saves.py

Covers:
- Season auto-save into /saves/profile/seasons/<id>.xml (<season version="5">),
  two-tab isolation without clobbering, Keep a copy with a delayed then aborted
  IndexedDB transaction + retry, unavailable storage, Load + Delete (2-press
  confirm) including cleanup of unreadable files.
- Device language persistence in /saves/device/settings.cfg across reload, and
  ?lang= overriding only the current session without overwriting saved settings.
- One-time non-destructive legacy migration from /saves/teams/import.xml and
  /saves/season_0.xml into /saves/profile/{clubs,seasons}/.
- Per-club files in /saves/profile/clubs/<id>.xml (<club version="1">): mouse,
  keyboard, simulated gamepad and touch editing, failed write + Retry, Reset
  Edits, copy identity + deletion, and preservation of existing Season files.
"""

import argparse
import xml.etree.ElementTree as ET
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path
from threading import Thread

from playwright.sync_api import sync_playwright

from test_touch import (
    QuietHandler,
    control_point,
    control_points,
    controls,
    install_gamepad,
    press_gamepad,
    touch,
    wait_for_control,
)


SEASONS_DIR = "/saves/profile/seasons"
CLUBS_DIR = "/saves/profile/clubs"
SETTINGS_FILE = "/saves/device/settings.cfg"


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


def read_file(page, path):
    return page.evaluate("""path => {
        return FS.analyzePath(path).exists ? FS.readFile(path, {encoding: 'utf8'}) : null;
    }""", path)


def list_xml(page, directory):
    return page.evaluate("""dir => {
        if (!FS.analyzePath(dir).exists) return [];
        return FS.readdir(dir)
            .filter(name => !name.startsWith('.') && name.toLowerCase().endsWith('.xml'))
            .sort();
    }""", directory)


def wait_write_complete(page, path):
    page.wait_for_function("path => Module.pnbWrites.get(path)?.status === 0", arg=path)


def wait_new_write(page, prefix, known):
    page.wait_for_function(
        """({prefix, known}) => {
            for (const [path, w] of Module.pnbWrites.entries()) {
                if (path.startsWith(prefix) && !known.includes(path) && w.status === 0) return true;
            }
            return false;
        }""",
        arg={"prefix": prefix, "known": sorted(known)},
    )
    return page.evaluate(
        """({prefix, known}) => {
            for (const [path, w] of Module.pnbWrites.entries()) {
                if (path.startsWith(prefix) && !known.includes(path) && w.status === 0) return path;
            }
            return null;
        }""",
        {"prefix": prefix, "known": sorted(known)},
    )


def saved_club_team(page, club_id="t1"):
    path = f"{CLUBS_DIR}/{club_id}.xml"
    wait_write_complete(page, path)
    root = ET.fromstring(read_file(page, path))
    assert root.tag == "club" and root.get("version") == "1"
    team = root.find("team")
    assert team is not None and team.get("id") == club_id
    return team


def start_new_season(page):
    # Front menu -> Season -> New Season -> Setup -> Start (auto-saves and opens Hub).
    keys(page, "ArrowDown", "Enter", "Enter", "Enter", "Enter")


def check_settings(context, base_url):
    page = open_game(context, base_url)
    assert read_file(page, SETTINGS_FILE) is None
    # Front menu: Play (0) -> down x4 -> Controls (4) -> down -> Language (6) -> Enter toggles fi -> en.
    keys(page, "ArrowDown", "ArrowDown", "ArrowDown", "ArrowDown", "ArrowDown", "Enter")
    wait_write_complete(page, SETTINGS_FILE)
    cfg = read_file(page, SETTINGS_FILE)
    assert cfg and "language = en" in cfg, f"expected language = en in {cfg!r}"

    reload_game(page)
    assert "language = en" in (read_file(page, SETTINGS_FILE) or "")

    # Rapid overlapping commits to the same path must never collide on a shared staging file.
    errors = []
    page.on("pageerror", lambda err: errors.append(str(err)))
    page.on("console", lambda msg: errors.append(msg.text) if msg.type == "error" else None)
    page.evaluate("""() => {
        for (let i = 0; i < 4; i++) {
            const staged = '/saves/device/settings.cfg.' + (100 + i) + '.tmp';
            FS.writeFile(staged, 'language = ' + (i % 2 === 0 ? 'fi' : 'en') + '\\n');
            Module.pnbCommitFile('/saves/device/settings.cfg', staged, 0, 1, 2);
        }
    }""")
    wait_write_complete(page, SETTINGS_FILE)
    assert not errors, f"concurrent same-path commits raised errors: {errors}"
    assert "language = en" in (read_file(page, SETTINGS_FILE) or "")

    # Query param overrides only this session, without overwriting saved settings.cfg.
    fi_tab = open_game(context, base_url + "?lang=fi")
    assert "language = en" in (read_file(fi_tab, SETTINGS_FILE) or "")
    fi_tab.close()
    page.close()
    print("Settings: language persistence in device/settings.cfg and ?lang= override passed")


def check_saves(context, url, screenshots):
    first = open_game(context, url)
    second = open_game(context, url.replace("lang=en", "lang=fi"))

    start_new_season(first)
    first_path = wait_new_write(first, SEASONS_DIR + "/", set())
    original = read_file(first, first_path)
    assert original and '<season version="5"' in original and "<alternate_kit " in original
    season = ET.fromstring(original)
    assert season.get("num_clubs") == "12" and season.get("regular_format") == "3"
    assert len(season.findall("regular_matches/m")) == 30

    check = open_game(context, url)
    assert read_file(check, first_path) == original
    check.close()

    # Stale second tab starts its own Season; must not clobber the first tab's file.
    start_new_season(second)
    second_path = wait_new_write(second, SEASONS_DIR + "/", {first_path})
    assert second_path != first_path
    other = read_file(second, second_path)
    assert other and '<season version="5"' in other
    second.close()
    first.close()

    page = open_game(context, url)
    assert read_file(page, first_path) == original, "a stale tab erased the first tab's save"
    assert read_file(page, second_path) == other

    # Open Season -> Load -> top season -> Hub, then test Keep a copy with a delayed + aborted IDB tx.
    keys(page, "ArrowDown", "Enter", "ArrowDown", "Enter", "Enter")
    page.evaluate("""() => {
        const blocker = IDBFS.dbs['/saves'].transaction(IDBFS.DB_STORE_NAME, 'readwrite');
        const store = blocker.objectStore(IDBFS.DB_STORE_NAME);
        function hold() {
            if (!window.unblock) store.get('/saves/profile/seasons').onsuccess = hold;
        }
        hold();
        const put = IDBObjectStore.prototype.put;
        IDBObjectStore.prototype.put = function(value, key) {
            const request = put.call(this, value, key);
            if (typeof key === 'string' && key.startsWith('/saves/profile/seasons/') && key.endsWith('.xml')) {
                IDBObjectStore.prototype.put = put;
                window.abortedPath = key;
                request.addEventListener('success', () => {
                    request.transaction.abort();
                    window.aborted = true;
                });
            }
            return request;
        };
    }""")
    keys(page, "ArrowLeft", "Enter")  # Focus Keep a copy, trigger save.
    page.wait_for_timeout(150)
    assert len(list_xml(page, SEASONS_DIR)) == 2
    page.evaluate("window.unblock = true")
    page.wait_for_function("window.aborted")
    aborted_path = page.evaluate("window.abortedPath")
    page.wait_for_function("path => Module.pnbWrites.get(path)?.status === 2", arg=aborted_path)
    assert read_file(page, aborted_path) is None, "aborted copy must not remain locally"
    if screenshots:
        page.screenshot(path=screenshots / "save-failed.png")
    check = open_game(context, url)
    assert read_file(check, aborted_path) is None, "aborted copy must not remain in IDBFS"
    check.close()

    # Retry Keep a copy in place: succeeds with a brand-new season file.
    keys(page, "Enter")
    copy_path = wait_new_write(page, SEASONS_DIR + "/", {first_path, second_path, aborted_path})
    copied = read_file(page, copy_path)
    assert copied and '<season version="5"' in copied

    # Unavailable storage fails cleanly without disturbing existing seasons.
    page.evaluate("Module._pnb_idbfs_ready = false")
    keys(page, "Enter")
    page.wait_for_timeout(150)
    assert len(list_xml(page, SEASONS_DIR)) == 3
    page.evaluate("Module._pnb_idbfs_ready = true")

    # Seed an unreadable season file, reload, and delete it via the 2-press Delete control on Load.
    broken_path = f"{SEASONS_DIR}/broken.xml"
    page.evaluate("""path => new Promise((resolve, reject) => {
        FS.writeFile(path, '<broken');
        FS.syncfs(false, error => error ? reject(error) : resolve());
    })""", broken_path)
    reload_game(page)
    assert read_file(page, broken_path) == "<broken"
    keys(page, "ArrowDown", "Enter", "ArrowDown", "Enter")  # Season -> Load.
    if screenshots:
        page.screenshot(path=screenshots / "season-load.png")
    # Row 3 (after 3 valid seasons) is broken.xml; its Delete button is the last Delete control on Load.
    dx, dy = control_points(page, "Delete")[-1]
    page.mouse.click(dx, dy, delay=80)
    page.wait_for_timeout(160)
    assert read_file(page, broken_path) == "<broken", "first Delete press must only arm confirmation"
    cx, cy = control_point(page, "Confirm?")
    page.mouse.click(cx, cy, delay=80)
    page.wait_for_function("path => Module.pnbWrites.get(path)?.status === 0", arg=broken_path)
    assert read_file(page, broken_path) is None
    reload_game(page)
    assert read_file(page, broken_path) is None
    assert set(list_xml(page, SEASONS_DIR)) == {
        Path(first_path).name,
        Path(second_path).name,
        Path(copy_path).name,
    }
    page.close()
    print("Season: auto-save, separate tabs, Keep a copy, failed tx retry, and 2-press Delete passed")


def check_club_kits(context, url, screenshots):
    page = open_game(context, url)
    def stock_kits():
        xml = read_file(page, "/data/teams.xml")
        club = ET.fromstring(xml).find("team[@id='t1']")
        return club.find("kit").attrib, club.find("alternate_kit").attrib

    def club_kits(club):
        return club.find("kit").attrib, club.find("alternate_kit").attrib

    def tap_label(label):
        wait_for_control(page, label)
        page.touchscreen.tap(*control_point(page, label))
        page.wait_for_timeout(160)

    def scroll_workspace(cdp, dy_px):
        box = page.locator("#canvas").bounding_box()
        sx = box["x"] + box["width"] * 0.5
        sy = box["y"] + box["height"] * 0.65
        touch(cdp, "touchStart", {"x": sx, "y": sy, "id": 2})
        page.wait_for_timeout(60)
        for frac in (0.33, 0.67, 1.0):
            touch(cdp, "touchMove", {"x": sx, "y": sy + dy_px * frac, "id": 2})
            page.wait_for_timeout(40)
        touch(cdp, "touchEnd")
        page.wait_for_timeout(160)

    def ensure_visible(cdp, label, dy_px):
        for _ in range(8):
            found = controls(page).get(label)
            if found and 0.18 <= found["y"] and found["y"] + found["h"] <= 0.92:
                return
            scroll_workspace(cdp, dy_px)
        assert label in controls(page), f"could not scroll {label!r} into view"

    home, away = stock_kits()
    # Clubs with the physical keyboard: on a phone held sideways the four modes stand two by two.
    keys(page, "ArrowRight", "ArrowDown", "Enter")
    # Narrow 2-step flow on a 667x375 touch phone: pick Vankkurit to open its workspace.
    if "Seuran nimi" not in controls(page):
        tap_label("Vankkurit")
    cdp = context.new_cdp_session(page)
    ensure_visible(cdp, "Vaihtoasu", -120)
    x, y = control_point(page, "Vaihtoasu")
    touch(cdp, "touchStart", {"x": x, "y": y, "id": 1})
    page.wait_for_timeout(160)
    touch(cdp, "touchEnd")
    page.wait_for_timeout(160)
    ensure_visible(cdp, "#15783c", -120)
    tap_label("#15783c")  # Forest Green jersey swatch.
    saved_club_team(page, "t1")
    if screenshots:
        page.screenshot(path=screenshots / "club-kit-away.png")
    ensure_visible(cdp, "Seuran nimi", 140)
    tap_label("Seuran nimi")
    tap_label(".")
    tap_label("q")
    if screenshots:
        page.screenshot(path=screenshots / "club-touch-keyboard.png")
    tap_label("Valmis")
    saved_club_team(page, "t1")
    reload_game(page)
    reloaded = ET.fromstring(read_file(page, f"{CLUBS_DIR}/t1.xml")).find("team")
    assert club_kits(reloaded) == (home, {**away, "jersey": "#15783c"}), "only the away jersey edit should survive reload"
    assert reloaded.findtext("team_name") == "Vankkurit.q"
    print("Clubs: touchscreen name and away-kit edits survived reload without changing the home kit")


def check_desktop_clubs(context, url, screenshots):
    page = open_game(context, url)
    # Seed legacy 1.5 drop-in club XML before any profile/.migrated marker exists.
    page.evaluate("""() => new Promise((resolve, reject) => {
        const stock = FS.readFile('/data/teams.xml', {encoding: 'utf8'});
        const imported = stock.match(/<team id="t1">[\\s\\S]*?<\\/team>/)[0].replace('Vankkurit', 'Imported');
        FS.mkdirTree('/saves/teams');
        FS.writeFile('/saves/teams/import.xml', imported);
        FS.syncfs(false, error => error ? reject(error) : resolve());
    })""")
    reload_game(page)
    # First boot after upgrade migrates /saves/teams/import.xml -> /saves/profile/clubs/t1.xml immediately,
    # and writes .migrated only after the migrated record commits to IDB.
    wait_write_complete(page, f"{CLUBS_DIR}/t1.xml")
    wait_write_complete(page, "/saves/profile/.migrated")
    assert read_file(page, "/saves/profile/.migrated") is not None
    start_new_season(page)
    season_path = wait_new_write(page, SEASONS_DIR + "/", set())
    season = read_file(page, season_path)
    assert season and "<team_name>Imported</team_name>" in season
    reload_game(page)

    def click_label(label, index=0):
        wait_for_control(page, label)
        page.mouse.click(*control_points(page, label)[index], delay=80)
        page.wait_for_timeout(160)

    def club(club_id="t1"):
        return saved_club_team(page, club_id)

    click_label("Clubs")
    click_label("Club Name")
    if screenshots:
        page.screenshot(path=screenshots / "club-mouse-keyboard.png")
    click_label("q")
    click_label("Done")
    assert club().findtext("team_name") == "Importedq"

    click_label("Roster (12)")
    click_label("Saukko")
    click_label("q")
    click_label("Cancel")
    # Saukko starts at Speed 5; four '-' presses step it down to 1.
    for _ in range(4):
        click_label("-", 0)
    first = club().find("players/player")
    assert (first.get("id"), first.findtext("name"), first.findtext("speed")) == ("p101", "Saukko", "1")
    click_label("v", 0)  # Move to slot 2.
    players = club().findall("players/player")
    assert (players[1].get("id"), players[1].findtext("name"), players[1].findtext("speed")) == ("p101", "Saukko", "1")

    reload_game(page)
    keys(page, "s", "s", "s", "Space", "Space")  # Keyboard 2 still navigates the outer menus.
    assert "Done" not in controls(page), "on-screen keyboard starts closed"
    keys(page, "Space")
    assert "Done" in controls(page), "keyboard activation opens the floating dialog"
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
    assert "Done" not in controls(page), "releasing the saving Enter must not reopen the dialog"

    reload_game(page)
    install_gamepad(page)
    for button in (13, 13, 13, 0, 0, 0, 12, 0, 13, 0):
        press_gamepad(page, 0, button)
    assert club().findtext("team_name") == "Importedq", "gamepad can erase and finish with the on-screen keyboard"
    assert club().findall("players/player")[1].findtext("speed") == "1"

    # Failed replacement must not touch the previous club file, and Retry saves the pending edit.
    t1_path = f"{CLUBS_DIR}/t1.xml"
    committed = read_file(page, t1_path)
    page.evaluate("Module._pnb_idbfs_ready = false")
    # Scroll the Kit workspace down if Alternate Kit or the Forest Green swatch sits near the viewport's bottom.
    for target in ("Alternate Kit", "#15783c"):
        for _ in range(4):
            c = controls(page).get(target)
            if c and c["y"] + c["h"] <= 0.84:
                break
            wx, wy = control_point(page, "Club Name") if "Club Name" in controls(page) else (600, 270)
            page.mouse.move(wx, wy)
            page.mouse.wheel(0, 240)
            page.wait_for_timeout(120)
        click_label(target)
    page.wait_for_function("path => Module.pnbWrites.get(path)?.status === 2", arg=t1_path)
    assert read_file(page, t1_path) == committed
    page.evaluate("Module._pnb_idbfs_ready = true")
    click_label("Try Again")
    assert club().find("alternate_kit").get("jersey") == "#15783c"
    assert read_file(page, season_path) == season, "editing clubs must not alter an existing Season file"

    # Reset Edits removes per-club overrides, keeps legacy import.xml untouched, and restores stock Vankkurit.
    click_label("Reset Edits")
    click_label("Confirm Reset?")
    page.wait_for_function(
        "path => Module.pnbWrites.get(path)?.status === 0 && !FS.analyzePath(path).exists", arg=t1_path
    )
    reload_game(page)
    assert list_xml(page, CLUBS_DIR) == []
    assert read_file(page, "/saves/teams/import.xml") is not None
    assert read_file(page, season_path) == season

    # Copy creates a new per-club file; deleting and copying again assigns a fresh club ID.
    click_label("Clubs")
    click_label("Copy club")
    old_copy_path = wait_new_write(page, CLUBS_DIR + "/", set())
    old_copy = ET.fromstring(read_file(page, old_copy_path)).find("team")
    assert old_copy.findtext("team_name") == "Vankkurit II"
    reload_game(page)
    click_label("Clubs")
    # Scroll the club list to reach the copy at the end of the catalog if needed.
    lx, ly = control_point(page, "Vankkurit")
    page.mouse.move(lx, ly)
    for _ in range(6):
        c = controls(page).get("Vankkurit II")
        if c and c["y"] + c["h"] <= 0.82:
            break
        page.mouse.wheel(0, 300)
        page.wait_for_timeout(120)
    click_label("Vankkurit II")
    click_label("Delete club")
    click_label("Confirm?")
    page.wait_for_function(
        "path => Module.pnbWrites.get(path)?.status === 0 && !FS.analyzePath(path).exists", arg=old_copy_path
    )
    page.mouse.move(lx, ly)
    for _ in range(6):
        c = controls(page).get("Vankkurit")
        if c and c["y"] >= 0.14:
            break
        page.mouse.wheel(0, -300)
        page.wait_for_timeout(120)
    click_label("Vankkurit")
    click_label("Copy club")
    new_copy_path = wait_new_write(page, CLUBS_DIR + "/", {old_copy_path})
    new_copy = ET.fromstring(read_file(page, new_copy_path)).find("team")
    assert new_copy.findtext("team_name") == "Vankkurit II" and new_copy.get("id") != old_copy.get("id")
    assert read_file(page, season_path) == season
    print("Clubs: legacy migration, per-club files, mouse/keyboard/gamepad, retry, reset and copy identity passed")


def check_export_import_and_diagnostics(context, url):
    import tempfile

    page = open_game(context, url)
    page.mouse.click(*control_point(page, "Clubs"), delay=80)
    page.wait_for_timeout(160)

    def click_label(label):
        wait_for_control(page, label)
        page.mouse.click(*control_point(page, label), delay=80)
        page.wait_for_timeout(160)

    # 1. Clubs Export triggers a browser download with a readable slug filename.
    with page.expect_download(timeout=5000) as dl_info:
        click_label("Export")
    dl = dl_info.value
    assert dl.suggested_filename == "vankkurit.xml", f"unexpected export filename: {dl.suggested_filename}"
    with tempfile.NamedTemporaryFile("w+", suffix=".xml", delete=False) as tmp:
        dl.save_as(tmp.name)
        xml_text = Path(tmp.name).read_text(encoding="utf-8")
        assert "<club " in xml_text and "<team_name>Vankkurit</team_name>" in xml_text
        # 2. Clubs Import via browser file picker updates the club and persists across reload.
        Path(tmp.name).write_text(
            xml_text.replace("<team_name>Vankkurit</team_name>", "<team_name>BrowserImported</team_name>"),
            encoding="utf-8",
        )
        with page.expect_file_chooser(timeout=5000) as fc_info:
            click_label("Import")
        fc_info.value.set_files(tmp.name)
        wait_write_complete(page, f"{CLUBS_DIR}/t1.xml")
        Path(tmp.name).unlink(missing_ok=True)
    reload_game(page)
    reloaded_club = ET.fromstring(read_file(page, f"{CLUBS_DIR}/t1.xml")).find("team")
    assert reloaded_club.findtext("team_name") == "BrowserImported"

    # 3. Diagnostics export lives under Controls -> Diagnostics and stays profile-free.
    click_label("Controls")
    click_label("Diagnostics")
    with page.expect_download(timeout=5000) as diag_dl_info:
        click_label("Export diagnostics")
    diag_dl = diag_dl_info.value
    assert diag_dl.suggested_filename == "pnb-diagnostics.txt", diag_dl.suggested_filename
    with tempfile.NamedTemporaryFile("w+", suffix=".txt", delete=False) as tmp:
        diag_dl.save_as(tmp.name)
        report = Path(tmp.name).read_text(encoding="utf-8")
        Path(tmp.name).unlink(missing_ok=True)
    assert "PNB" in report and "BrowserImported" not in report, "diagnostics report must be profile-free"
    print("Clubs Export/Import and Controls -> Diagnostics export passed")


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
                check_settings(context, url)
                context.close()
                context = browser.new_context(viewport={"width": 960, "height": 540}, service_workers="block")
                check_saves(context, url + "?lang=en", screenshots)
                context.close()
                context = browser.new_context(viewport={"width": 960, "height": 540}, service_workers="block")
                check_desktop_clubs(context, url + "?lang=en", screenshots)
                context.close()
                context = browser.new_context(
                    viewport={"width": 960, "height": 540}, accept_downloads=True, service_workers="block"
                )
                check_export_import_and_diagnostics(context, url + "?lang=en")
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
