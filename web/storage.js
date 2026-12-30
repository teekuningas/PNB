// IDBFS populates /saves at startup. A reverse sync would mirror the entire stale
// directory, deleting files created in other tabs. Commit only the requested key.
Module.pnbWrites = new Map();
Module.pnbCommitFile = function (path, source, complete, pending, failed) {
    let settle;
    const write = {
        status: pending,
        done: new Promise((resolve) => {
            settle = resolve;
        }),
    };
    Module.pnbWrites.set(path, write);
    const staged = source && source !== path;
    function safeUnlink(target) {
        try {
            if (target && FS.analyzePath(target).exists) FS.unlink(target);
        } catch (_) {}
    }
    function fail(error) {
        console.error("PNB: could not save " + path, error);
        write.status = failed;
        if (staged) safeUnlink(source);
        settle(false);
    }
    if (!Module._pnb_idbfs_ready) {
        fail("Browser storage unavailable");
        return write.status;
    }

    // The pinned IDBFS adapter supplies the same entries and directory metadata
    // its startup reader expects. A successful request is not yet a commit.
    let tx;
    try {
        const root = Module.pnbSaveRoot || "/saves";
        const db = IDBFS.dbs[root];
        tx = db.transaction(IDBFS.DB_STORE_NAME, "readwrite");
        tx.onabort = () => fail(tx.error || "Transaction aborted");
        tx.oncomplete = () => {
            try {
                if (staged && FS.analyzePath(source).exists) FS.rename(source, path);
                if (!source && FS.analyzePath(path).exists) FS.unlink(path);
                write.status = complete;
                settle(true);
            } catch (error) {
                fail(error);
            }
        };
        const store = tx.objectStore(IDBFS.DB_STORE_NAME);
        function put(local, key) {
            IDBFS.loadLocalEntry(local, (error, entry) => {
                if (error) throw error;
                store.put(entry, key);
            });
        }
        if (!source) {
            store.delete(path);
        } else {
            let idx = root.length;
            while (true) {
                const slash = path.indexOf("/", idx + 1);
                if (slash < 0) break;
                const ancestor = path.slice(0, slash);
                put(ancestor, ancestor);
                idx = slash;
            }
            put(source, path);
        }
    } catch (error) {
        if (tx) {
            tx.onabort = null;
            tx.abort();
        }
        fail(error);
    }
    return write.status;
};

Module.pnbCommitAfterPending = function (path, source, complete, pending, failed) {
    const prior = Array.from(Module.pnbWrites.values())
        .map((w) => w && w.done)
        .filter(Boolean);
    let settle;
    const gate = {
        status: pending,
        done: new Promise((resolve) => {
            settle = resolve;
        }),
    };
    Module.pnbWrites.set(path, gate);
    Promise.all(prior).then((results) => {
        if (!results.every(Boolean)) {
            try {
                if (source && source !== path && FS.analyzePath(source).exists) FS.unlink(source);
            } catch (_) {}
            gate.status = failed;
            settle(false);
            return;
        }
        try {
            if (source && source !== path && FS.analyzePath(source).exists) FS.rename(source, path);
        } catch (error) {
            console.error("PNB: could not finalize " + path, error);
            gate.status = failed;
            settle(false);
            return;
        }
        Module.pnbCommitFile(path, path, complete, pending, failed);
        const committed = Module.pnbWrites.get(path);
        if (committed && committed.done) {
            committed.done.then(settle);
        } else {
            settle(false);
        }
    });
    return gate.status;
};
