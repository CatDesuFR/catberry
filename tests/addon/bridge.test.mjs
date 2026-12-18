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
