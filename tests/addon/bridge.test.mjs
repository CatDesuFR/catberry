import test from 'node:test';
import assert from 'node:assert/strict';
import { load } from './load.mjs';

const doc = { head: { appendChild() {} }, createElement: () => ({}) };

test('a call the helper never acknowledges is rejected', { timeout: 2000 }, async () => {
    const ctx = load(['bridge.js'], { document: doc, __spotifyaoCall() {} });
    ctx.__spotifyao.ackTimeoutMs = 50;
    await assert.rejects(ctx.__spotifyao.call('ping'), /helper isn't running/);
});

test('an acknowledged call waits for its reply', { timeout: 2000 }, async () => {
    const ctx = load(['bridge.js'], { document: doc });
    ctx.__spotifyaoCall = payload => {
        const { id } = JSON.parse(payload);
        ctx.__spotifyao.ack(id);
        setTimeout(() => ctx.__spotifyao.reply({ id, ok: true, result: 'pong' }), 100);
    };
    ctx.__spotifyao.ackTimeoutMs = 50;
    assert.equal(await ctx.__spotifyao.call('ping'), 'pong');
});

test('an error reply rejects with its message', { timeout: 2000 }, async () => {
    const ctx = load(['bridge.js'], { document: doc });
    ctx.__spotifyaoCall = payload => {
        const { id } = JSON.parse(payload);
        ctx.__spotifyao.reply({ id, ok: false, error: 'nope' });
    };
    await assert.rejects(ctx.__spotifyao.call('x'), /nope/);
});

// Ctrl+R: Spotify ignores the page reloading itself, so the helper reloads it
// (the way DevTools does); location.reload only when the helper isn't there.
function pressCtrlR(ctx) {
    const handlers = ctx.__keydown;
    const e = { key: 'r', ctrlKey: true, repeat: false, altKey: false, preventDefault() {}, stopPropagation() {} };
    for (const h of handlers) h(e);
}

test('Ctrl+R asks the helper to reload Spotify', () => {
    let asked = 0, selfReloads = 0;
    const ctx2 = load(['lib/guards.js', 'bridge.js'], {
        document: doc, __keydown: [], __spotifyaoReload() { asked++; }, location: { reload() { selfReloads++; } },
        addEventListener(type, fn) { if (type === 'keydown') this.__keydown.push(fn); },
    });
    pressCtrlR(ctx2);
    assert.equal(asked, 1);
    assert.equal(selfReloads, 0);
});

test('Ctrl+R without the helper reloads the page itself', () => {
    let selfReloads = 0;
    const ctx = load(['lib/guards.js', 'bridge.js'], {
        document: doc, __keydown: [], location: { reload() { selfReloads++; } },
        addEventListener(type, fn) { if (type === 'keydown') this.__keydown.push(fn); },
    });
    pressCtrlR(ctx);
    assert.equal(selfReloads, 1);
});
