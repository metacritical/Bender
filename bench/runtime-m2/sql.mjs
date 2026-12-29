const bun = !!globalThis.Bun;
const DB = bun ? (await import("bun:sqlite")).Database :
                 (await import("node:sqlite")).DatabaseSync;
const db = new DB(":memory:");
db.exec("CREATE TABLE t(id INTEGER PRIMARY KEY)");
const insert = db.prepare("INSERT INTO t DEFAULT VALUES");
const t = performance.now();
db.exec("BEGIN");
for (let i = 0; i < 10000; i++) insert.run();
db.exec("COMMIT");
const ms = performance.now() - t;
const {n,v} = db.prepare("SELECT count(*) n, sqlite_version() v FROM t").get();
console.log(ms,n,v);
db.close();
