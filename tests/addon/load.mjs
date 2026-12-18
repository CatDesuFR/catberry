// Loads add-on files into a fresh sandbox, the way the bundle runs them.
import fs from 'node:fs';
import vm from 'node:vm';

export function load(files, extra = {}) {
    const ctx = vm.createContext({ console, setTimeout, clearTimeout, Promise, JSON, Map, Set, Error, URL, SAO_CSS: '', ...extra });
    ctx.window = ctx;
    ctx.globalThis = ctx;
    for (const f of files) vm.runInContext(`{\n${fs.readFileSync(new URL(`../../addon/${f}`, import.meta.url), 'utf8')}\n}`, ctx);
    return ctx;
}
