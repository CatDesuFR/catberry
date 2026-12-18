import test from 'node:test';
import assert from 'node:assert/strict';
import { load } from './load.mjs';

const { __spotifyaoLib: SAO } = load(['lib/guards.js']);
const t = { timeout: 2000 };
const sleep = ms => new Promise(r => setTimeout(r, ms));

test('queued saves run one at a time, in order', t, async () => {
    const log = [];
    const save = SAO.queued(async n => { log.push('start ' + n); await sleep(n === 1 ? 30 : 1); log.push('end ' + n); });
    await Promise.all([save(1), save(2), save(3)]);
    assert.deepEqual(log, ['start 1', 'end 1', 'start 2', 'end 2', 'start 3', 'end 3']);
});

test('a failed save does not block the next', t, async () => {
    const save = SAO.queued(async n => { if (n === 1) throw new Error('x'); return n; });
    await assert.rejects(save(1));
    assert.equal(await save(2), 2);
});

test('only public local files can be made local only', t, () => {
    const editable = () => true;
    assert.equal(SAO.canMakeLocalOnly({ uri: 'spotify:local:a::b:1', uid: 'u', isLocal: true }, editable), true);
    assert.equal(SAO.canMakeLocalOnly({ uri: 'spotify:track:x', uid: 'u', isLocal: false }, editable), false);
    assert.equal(SAO.canMakeLocalOnly({ uri: 'spotify:local:a::b:1', uid: 'u', isLocal: true, saoLocalId: 'l' }, editable), false);
    assert.equal(SAO.canMakeLocalOnly({ uri: 'spotify:local:a::b:1', uid: 'u', isLocal: true }, () => false), false);
});

test('play falls back to the original request when the rewritten one fails', t, async () => {
    const calls = [];
    const orig = async (...a) => { calls.push(a[0]); if (a[0] === 'rewritten') throw new Error('rejected'); return 'played ' + a[0]; };
    const play = SAO.wrapPlay(orig, [async () => ['rewritten', 'o', {}]]);
    assert.equal(await play('original', 'o', {}), 'played original');
    assert.deepEqual(calls, ['rewritten', 'original']);
});

test('play uses the rewrite when it works, and hooks that throw are skipped', t, async () => {
    const orig = async c => 'played ' + c;
    const play = SAO.wrapPlay(orig, [async () => { throw new Error('bad hook'); }, async () => ['rewritten']]);
    assert.equal(await play('original'), 'played rewritten');
    assert.equal(await SAO.wrapPlay(orig, [async () => null])('original'), 'played original');
});

test('Ctrl+R (Cmd+R on a Mac) reloads; other keys do not', t, () => {
    assert.equal(SAO.isReloadKey({ key: 'r', ctrlKey: true }), true);
    assert.equal(SAO.isReloadKey({ key: 'R', ctrlKey: true, shiftKey: true }), true);
    assert.equal(SAO.isReloadKey({ key: 'r', metaKey: true }), true);
    assert.equal(SAO.isReloadKey({ key: 'r' }), false);
    assert.equal(SAO.isReloadKey({ key: 'r', ctrlKey: true, altKey: true }), false);
    assert.equal(SAO.isReloadKey({ key: 't', ctrlKey: true }), false);
    assert.equal(SAO.isReloadKey({ key: 'r', ctrlKey: true, repeat: true }), false);
});
