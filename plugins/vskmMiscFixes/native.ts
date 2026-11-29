/*
 * vskm (catberry) - lets `catberry vskm unload` stop plugins in a running
 * Vesktop, so they put back what they changed (audio share settings, Discord's
 * GIF and emoji settings) before Vesktop is closed.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The program writes the plugin names, one per line, to
 * $XDG_CONFIG_HOME/catberry/vskm-stop and waits for the file to go away.
 * This runs in Vesktop's main process whenever vskm's Vencord is loaded.
 */

import { execFile } from "child_process";
import { app, BrowserWindow, net } from "electron";
import { existsSync, readFileSync, unlinkSync } from "fs";
import { appendFile, mkdir, writeFile } from "fs/promises";
import { homedir } from "os";
import { join } from "path";

const configHome = process.env.XDG_CONFIG_HOME || join(homedir(), ".config");
const request = join(configHome, "catberry", "vskm-stop");
let busy = false;

async function stopPlugins() {
    if (busy || !existsSync(request)) return;
    busy = true;
    try {
        const names = readFileSync(request, "utf-8").split("\n").map(s => s.trim()).filter(Boolean);
        const code = `(() => { for (const n of ${JSON.stringify(names)}) {
            const p = Vencord.Plugins.plugins[n]; if (p?.started) Vencord.Plugins.stopPlugin(p);
        } })()`;
        for (const win of BrowserWindow.getAllWindows())
            await win.webContents.executeJavaScript(code).catch(() => { });
        // Saving the settings the plugins put back is not instant.
        await new Promise(r => setTimeout(r, 1500));
    } finally {
        try { unlinkSync(request); } catch { }
        busy = false;
    }
}

setInterval(stopPlugins, 500);

export function vskmAlive() {
    return true;
}

// ---- Misc Fixes: saving a picture at full quality ----

// Saves a Discord picture into the Downloads folder; returns where. Only
// Discord's picture server is accepted.
export async function downloadPicture(_: unknown, url: string, name: string): Promise<string> {
    const u = new URL(url);
    if (u.protocol !== "https:" || u.hostname !== "cdn.discordapp.com") throw new Error("not a Discord picture");
    const res = await net.fetch(u.toString());
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const data = Buffer.from(await res.arrayBuffer());
    const dir = app.getPath("downloads");
    await mkdir(dir, { recursive: true });
    const safe = name.replace(/[\\/:*?"<>|\x00-\x1f]/g, "_").slice(0, 120) || "picture.png";
    const dot = safe.lastIndexOf(".");
    let file = join(dir, safe);
    for (let i = 1; existsSync(file); i++) file = join(dir, `${safe.slice(0, dot)} (${i})${safe.slice(dot)}`);
    await writeFile(file, data);
    return file;
}

// ---- Screen share sound: route app audio into Vesktop's virtual mic ----
//
// The known Vesktop/venmic bug (Vencord/venmic#49) on Linux: when you share a
// screen with sound, WirePlumber links your real microphone into venmic's
// capture sink and the app's audio never gets there, so viewers hear your mic
// instead of the game. The manual fix people use in qpwgraph is to feed the
// app's audio into venmic's sink and unlink the mic. This does that with
// pw-link whenever venmic's sink ("vencord-sink") appears, and keeps it right
// as apps start and stop making sound. Needs PipeWire (pw-dump, pw-link).

const audioLog = join(configHome, "catberry", "vskm-audio.log");
let relinkEnabled = false;
let relinkTimer: ReturnType<typeof setInterval> | undefined;
let pwMissingLogged = false;
let loggedGraphForThisShare = false;

function run(cmd: string, args: string[]): Promise<{ code: number; out: string; }> {
    return new Promise(resolve => {
        execFile(cmd, args, { timeout: 4000, maxBuffer: 16 * 1024 * 1024 }, (err, stdout) => {
            resolve({ code: err ? ((err as any).code ?? 1) : 0, out: stdout?.toString() ?? "" });
        });
    });
}

async function note(line: string) {
    try {
        await mkdir(join(configHome, "catberry"), { recursive: true });
        await appendFile(audioLog, `${new Date().toISOString()} ${line}\n`);
    } catch { }
}

// The PipeWire graph, from pw-dump, as nodes / ports / links we can act on.
interface Graph {
    nodes: Map<number, { name: string; mediaClass: string; appName: string; appPid: string; }>;
    ports: Map<number, { node: number; dir: string; channel: string; }>;
    links: { id: number; outNode: number; outPort: number; inNode: number; inPort: number; }[];
}

async function dump(): Promise<Graph | null> {
    const { code, out } = await run("pw-dump", []);
    if (code !== 0 || !out) return null;
    let objs: any[];
    try { objs = JSON.parse(out); } catch { return null; }
    const g: Graph = { nodes: new Map(), ports: new Map(), links: [] };
    for (const o of objs) {
        const p = o?.info?.props ?? {};
        if (o.type?.endsWith("Node")) {
            g.nodes.set(o.id, {
                name: p["node.name"] ?? "",
                mediaClass: p["media.class"] ?? "",
                appName: p["application.name"] ?? "",
                appPid: String(p["application.process.id"] ?? ""),
            });
        } else if (o.type?.endsWith("Port")) {
            g.ports.set(o.id, { node: p["node.id"], dir: p["port.direction"] ?? "", channel: p["audio.channel"] ?? "" });
        } else if (o.type?.endsWith("Link")) {
            const i = o.info ?? {};
            g.links.push({
                id: o.id,
                outNode: i["output-node-id"], outPort: i["output-port-id"],
                inNode: i["input-node-id"], inPort: i["input-port-id"],
            });
        }
    }
    return g;
}

function portsOf(g: Graph, node: number, dir: string) {
    const out: { id: number; channel: string; }[] = [];
    for (const [id, pt] of g.ports) if (pt.node === node && pt.dir === dir) out.push({ id, channel: pt.channel });
    return out;
}

// Match an output port to an input port by channel (FL to FL...), falling back
// to order when channels aren't named.
function pairPorts(outs: { id: number; channel: string; }[], ins: { id: number; channel: string; }[]) {
    const pairs: [number, number][] = [];
    const insLeft = [...ins];
    for (const o of outs) {
        let j = insLeft.findIndex(i => i.channel && i.channel === o.channel);
        if (j < 0) j = 0;
        if (insLeft[j]) { pairs.push([o.id, insLeft[j].id]); insLeft.splice(j, 1); }
    }
    return pairs;
}

async function relinkTick() {
    if (!relinkEnabled) return;
    const g = await dump();
    if (!g) {
        if (!pwMissingLogged) { pwMissingLogged = true; note("pw-dump not available: install pipewire tools (pw-dump, pw-link)"); }
        return;
    }
    let sinkId = -1;
    for (const [id, n] of g.nodes) if (n.name === "vencord-sink") sinkId = id;
    if (sinkId < 0) { loggedGraphForThisShare = false; return; } // no share with sound right now

    // Vesktop's own audio (the call, other people's voices) must not go into the
    // stream, or viewers hear an echo. Exclude it by its process and name.
    const audioServicePid = app.getAppMetrics().find(m => m.name === "Audio Service")?.pid?.toString() ?? "";
    const isDiscord = (nid: number) => {
        const n = g.nodes.get(nid);
        if (!n) return true;
        if (audioServicePid && n.appPid === audioServicePid) return true;
        return /vesktop|discord|electron/i.test(n.appName) || /^(vencord|venmic)/.test(n.name);
    };
    const isRealMic = (nid: number) => {
        const n = g.nodes.get(nid);
        return !!n && n.mediaClass.startsWith("Audio/Source") && !/virtual/i.test(n.mediaClass) && !/^(vencord|venmic)/.test(n.name);
    };

    if (!loggedGraphForThisShare) {
        loggedGraphForThisShare = true;
        const streams = [...g.nodes].filter(([, n]) => n.mediaClass === "Stream/Output/Audio").map(([id, n]) => `${id}:${n.name || n.appName}`);
        const mics = [...g.nodes].filter(([id]) => isRealMic(id)).map(([id, n]) => `${id}:${n.name}`);
        note(`share started. vencord-sink=${sinkId}; app streams=[${streams.join(", ")}]; mics=[${mics.join(", ")}]; audioServicePid=${audioServicePid}`);
    }

    const sinkIns = portsOf(g, sinkId, "in");
    if (!sinkIns.length) return;
    const hasLink = (o: number, i: number) => g.links.some(l => l.outPort === o && l.inPort === i);

    // 1) Every app's audio (not Discord/Vesktop) feeds venmic's sink.
    for (const [nid, n] of g.nodes) {
        if (n.mediaClass !== "Stream/Output/Audio" || isDiscord(nid)) continue;
        const pairs = pairPorts(portsOf(g, nid, "out"), sinkIns);
        for (const [o, i] of pairs) {
            if (hasLink(o, i)) continue;
            const r = await run("pw-link", [String(o), String(i)]);
            if (r.code === 0) note(`linked app ${nid} (${n.name || n.appName}) port ${o} -> sink port ${i}`);
        }
    }

    // 2) The real microphone must not feed venmic (that is the bug).
    for (const l of g.links) {
        if (l.inNode === sinkId && isRealMic(l.outNode)) {
            const r = await run("pw-link", ["-d", String(l.id)]);
            if (r.code === 0) note(`unlinked microphone ${l.outNode} from venmic sink (link ${l.id})`);
        }
    }
}

// Turned on/off from the plugin (only when the screen-share sound fix wants it).
export async function setAudioRelink(_: unknown, enabled: boolean) {
    relinkEnabled = enabled;
    if (enabled && !relinkTimer) {
        relinkTimer = setInterval(() => { relinkTick().catch(() => { }); }, 1500);
        note("audio routing fix: on");
    } else if (!enabled && relinkTimer) {
        clearInterval(relinkTimer);
        relinkTimer = undefined;
        loggedGraphForThisShare = false;
        note("audio routing fix: off");
    }
}
