// IDBFS populates /saves at startup. A reverse sync would mirror the entire stale
// directory, deleting files created in other tabs. Commit only the requested key.
Module.pnbWrites = new Map();
Module.pnbCommitFile = function (path, source, complete, pending, failed) {
    const write = { status: pending };
    Module.pnbWrites.set(path, write);
    const staged = source && source !== path;
    function fail(error) {
        console.error("PNB: could not save " + path, error);
        write.status = failed;
        if (staged) FS.unlink(source);
    }
    if (!Module._pnb_idbfs_ready) {
        fail("Browser storage unavailable");
        return write.status;
    }

    // The pinned IDBFS adapter supplies the same entries and directory metadata
    // its startup reader expects. A successful request is not yet a commit.
    let tx;
    try {
        const db = IDBFS.dbs["/saves"];
        tx = db.transaction(IDBFS.DB_STORE_NAME, "readwrite");
        tx.onabort = () => fail(tx.error || "Transaction aborted");
        tx.oncomplete = () => {
            if (staged) FS.rename(source, path);
            if (!source && FS.analyzePath(path).exists) FS.unlink(path);
            write.status = complete;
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
            let idx = "/saves".length;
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
